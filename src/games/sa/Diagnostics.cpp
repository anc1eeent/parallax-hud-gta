#include "games/sa/Diagnostics.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <CCutsceneMgr.h>
#include <CGame.h>
#include <CMenuManager.h>
#include <CPlayerPed.h>
#include <CStreaming.h>
#include <CTheScripts.h>
#include <CVehicle.h>
#include <CWorld.h>
#include <RenderWare.h>
#include <d3d9.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/Crash.h"
#include "core/Guard.h"
#include "core/LoadedFiles.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/Watch.h"
#include "games/sa/GameLoop.h"
#include "games/sa/Hooks.h"
#include "games/sa/Loading.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/ModSettings.h"
#include "games/sa/Panorama.h"
#include "games/sa/ScriptList.h"
#include "games/sa/SettingsScreen.h"
#include "games/sa/map/MapScreen.h"

namespace parallax::sa::diagnostics
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using std::chrono::duration;
        using std::chrono::seconds;

        // A name of the game: up to eight letters, and no zero after the eighth.
        struct Name
        {
            std::array<char, 9> text{};

            bool operator==(const Name&) const = default;
        };

        Name NameOf(const char* letters)
        {
            Name name;
            for (std::size_t i = 0; i + 1 < name.text.size() && letters[i] != '\0'; ++i)
            {
                name.text[i] = letters[i] >= ' ' && letters[i] <= '~' ? letters[i] : '?';
            }
            return name;
        }

        // The game as it was in the last frame. The report of a crash reads only this, because by then nothing else can be
        // relied on.
        struct Snapshot
        {
            unsigned int frames = 0;
            int worlds = 0;
            const char* screen = "none";
            bool hasPlayer = false;
            std::array<float, 3> place{};
            int interior = 0;
            int vehicle = 0; // the number of its model, 0 on foot
            Name mission;    // empty between the missions
            Name cutscene;
            unsigned char life = PLAYERSTATE_PLAYING;
        };
        constinit Snapshot gNow{};
        constinit DWORD gStartedAt = 0;

        struct State
        {
            Snapshot before; // the frame before
            Clock::time_point lastFrame{};
            // Since the last line about the speed.
            int counted = 0;
            float countedMs = 0.0f;
            float slowestMs = 0.0f;
            int countedWorlds = 0;
            int stillLines = 0;
            Clock::time_point lookedAtMemory{};
            std::size_t memoryStep = 0;
            int lines = 0;     // about what the player does
            int lostLines = 0; // about Direct3D
            int inputLines = 0;
            bool wasByGamepad = false;
            bool isDeviceLost = false;
            bool isVideoWritten = false;
            const char* phaseBefore = nullptr;
            Clock::time_point worldReadyAt{};
            bool areScriptsWritten = true;
            std::unordered_set<std::uintptr_t> knownFiles; // by their address
        };

        // A function-local static, constructed on first use (see Panorama.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        // --- The computer -----------------------------------------------------------------------------------

        std::string SystemName()
        {
            const HMODULE system = GetModuleHandleW(L"ntdll.dll");
            RTL_OSVERSIONINFOW version{};
            version.dwOSVersionInfoSize = sizeof(version);
            // GetVersionEx() tells every program without a manifest that this is Windows 8.
            using GetVersion = LONG(WINAPI*)(RTL_OSVERSIONINFOW*);
            if (const auto get = reinterpret_cast<GetVersion>(GetProcAddress(system, "RtlGetVersion")))
            {
                get(&version);
            }
            std::string name =
                std::format("Windows {}.{}.{}", version.dwMajorVersion, version.dwMinorVersion, version.dwBuildNumber);
            using GetWineVersion = const char*(__cdecl*)();
            if (const auto get = reinterpret_cast<GetWineVersion>(GetProcAddress(system, "wine_get_version")))
            {
                name = std::format("Wine {}, which shows itself as {}", get(), name);
            }
            return name;
        }

        std::string ProcessorName()
        {
            std::array<char, 128> name{};
            DWORD size = static_cast<DWORD>(name.size() - 1);
            RegGetValueA(HKEY_LOCAL_MACHINE, R"(HARDWARE\DESCRIPTION\System\CentralProcessor\0)", "ProcessorNameString",
                         RRF_RT_REG_SZ, nullptr, name.data(), &size);
            const std::string_view text = name.data();
            const std::size_t end = text.find_last_not_of(' ');
            return end == std::string_view::npos ? "an unknown processor" : std::string(text.substr(0, end + 1));
        }

        MEMORYSTATUSEX Memory()
        {
            MEMORYSTATUSEX memory{};
            memory.dwLength = sizeof(memory);
            GlobalMemoryStatusEx(&memory);
            return memory;
        }

        // The known programs of version 1.0 differ in their size.
        std::string DescribeProgram()
        {
            std::array<wchar_t, 1024> path{};
            GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            const std::filesystem::path file(path.data());
            std::error_code error;
            const std::uintmax_t size = std::filesystem::file_size(file, error);
            return std::format("{}, {} bytes", log::ToUtf8(file.filename()), error ? 0 : size);
        }

        void WriteDevice(bool isLost)
        {
            constexpr int kMostLines = 40;
            State& state = Current();
            if (state.isDeviceLost != isLost && ++state.lostLines <= kMostLines)
            {
                log::Info("Direct3D: {}", isLost ? "the game gives the screen away" : "the game has the screen again");
            }
            state.isDeviceLost = isLost;
        }

        void WriteVideo()
        {
            IDirect3DDevice9* device = static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
            IDirect3D9* direct3d = nullptr;
            if (!device || FAILED(device->GetDirect3D(&direct3d)) || !direct3d)
            {
                return;
            }
            D3DDEVICE_CREATION_PARAMETERS creation{};
            device->GetCreationParameters(&creation);
            D3DADAPTER_IDENTIFIER9 card{};
            if (SUCCEEDED(direct3d->GetAdapterIdentifier(creation.AdapterOrdinal, 0, &card)))
            {
                log::Info("Video card: {}, driver {} {}.{}.{}.{}", card.Description, card.Driver,
                          HIWORD(card.DriverVersion.HighPart), LOWORD(card.DriverVersion.HighPart),
                          HIWORD(card.DriverVersion.LowPart), LOWORD(card.DriverVersion.LowPart));
            }
            direct3d->Release();

            IDirect3DSwapChain9* chain = nullptr;
            D3DPRESENT_PARAMETERS picture{};
            if (SUCCEEDED(device->GetSwapChain(0, &chain)) && chain)
            {
                chain->GetPresentParameters(&picture);
                chain->Release();
                log::Info("Screen: {} x {}, {}, anti-aliasing {}, {}", picture.BackBufferWidth, picture.BackBufferHeight,
                          picture.Windowed ? "in a window" : "full screen", static_cast<int>(picture.MultiSampleType),
                          picture.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE ? "without VSync" : "with VSync");
            }
        }

        // --- The other mods ---------------------------------------------------------------------------------

        // Writes only the files that weren't there the last time.
        void WriteLoadedFiles()
        {
            const bool isFirst = Current().knownFiles.empty();
            const std::vector<LoadedFile> files = FindLoadedFiles(Current().knownFiles);
            if (files.empty())
            {
                return;
            }
            log::Info("{} {} files of mods, libraries and other programs:",
                      isFirst ? "In the game are" : "New in the game are", files.size());
            for (const LoadedFile& file : files)
            {
                log::Info("    {}{}{}{}{}, {} KB at 0x{:08X}", file.isInGame ? "" : "from elsewhere: ", file.name,
                          file.version.empty() ? "" : ", version " + file.version, file.made.empty() ? "" : ", made on ",
                          file.made, file.size / 1024, file.address);
            }
        }

        // The scripts that run beside the ones of the game: those of CLEO, and with every mod for the story also others.
        void WriteScripts()
        {
            const auto* main = reinterpret_cast<const unsigned char*>(CTheScripts::ScriptSpace);
            std::string names;
            std::size_t all = 0;
            int others = 0;
            for (const CRunningScript* script = CTheScripts::pActiveScripts; script && all < script_list::kMostScripts;
                 script = script->m_pNext, ++all)
            {
                if (script_list::IsFromOutside(script->m_pBaseIP, main))
                {
                    names += names.empty() ? "" : ", ";
                    names += NameOf(script->m_szName).text.data();
                    ++others;
                }
            }
            log::Info("Scripts: {} run, {} of them from outside of the main script{}{}", all, others,
                      names.empty() ? "" : ": ", names);
        }

        // --- The game while it runs -------------------------------------------------------------------------

        const char* ScreenName()
        {
            if (settings_screen::IsOpen())
            {
                return "settings";
            }
            if (map_screen::IsOpen())
            {
                return "map";
            }
            if (loading::IsActive())
            {
                return "loading screen";
            }
            if (panorama::IsActive())
            {
                return "start menu";
            }
            return FrontEndMenuManager.m_bMenuActive ? "menu" : "none";
        }

        Name MissionName()
        {
            if (!CTheScripts::IsPlayerOnAMission())
            {
                return {};
            }
            std::size_t count = 0;
            for (const CRunningScript* script = CTheScripts::pActiveScripts; script && count < script_list::kMostScripts;
                 script = script->m_pNext, ++count)
            {
                if (script->m_bIsMission)
                {
                    return NameOf(script->m_szName);
                }
            }
            return {}; // for a moment after a save is loaded, there is a mission without a script
        }

        void TakeSnapshot()
        {
            ++gNow.frames;
            gNow.screen = ScreenName();
            const CPlayerPed* player = FindPlayerPed(-1);
            gNow.hasPlayer = player != nullptr;
            if (!player || panorama::HoldsGame())
            {
                gNow.mission = {};
                gNow.cutscene = {};
                return;
            }
            const CVector place = FindPlayerCoors(-1);
            gNow.place = {place.x, place.y, place.z};
            gNow.interior = CGame::currArea;
            const CVehicle* vehicle = FindPlayerVehicle(-1, false);
            gNow.vehicle = vehicle ? vehicle->m_nModelIndex : 0;
            gNow.mission = MissionName();
            gNow.cutscene = CCutsceneMgr::ms_running ? NameOf(CCutsceneMgr::ms_cutsceneName) : Name{};
            gNow.life = CWorld::Players[0].m_nPlayerState;
        }

        // Tells what has changed for the player since the last frame.
        void WriteChanges()
        {
            constexpr int kMostLines = 600; // a script that turns something on and off all the time
            State& state = Current();
            const Snapshot before = std::exchange(state.before, gNow);
            if (panorama::HoldsGame() || !gNow.hasPlayer || !before.hasPlayer || state.lines >= kMostLines)
            {
                return;
            }
            const auto change = [&state]<class... Args>(std::format_string<Args...> format, Args&&... args)
            {
                ++state.lines;
                log::Info(format, std::forward<Args>(args)...);
            };
            const auto place = []
            {
                const auto [x, y, z] = gNow.place;
                return std::format("{:.0f}, {:.0f}, {:.0f}", x, y, z);
            };
            if (gNow.interior != before.interior)
            {
                change("Player: {} at {}", gNow.interior == 0 ? "outdoors" : std::format("in interior {}", gNow.interior),
                       place());
            }
            if (gNow.mission != before.mission)
            {
                if (before.mission != Name{})
                {
                    change("Player: mission {} is over", before.mission.text.data());
                }
                if (gNow.mission != Name{})
                {
                    change("Player: mission {} begins at {}", gNow.mission.text.data(), place());
                }
            }
            if (gNow.cutscene != before.cutscene)
            {
                change("Player: cutscene {} {}", (gNow.cutscene != Name{} ? gNow.cutscene : before.cutscene).text.data(),
                       gNow.cutscene != Name{} ? "begins" : "is over");
            }
            if (gNow.life != before.life && gNow.life != PLAYERSTATE_PLAYING)
            {
                change("Player: {} at {}", gNow.life == PLAYERSTATE_HASDIED           ? "has died"
                                           : gNow.life == PLAYERSTATE_HASBEENARRESTED ? "has been arrested"
                                                                                      : "has failed the mission",
                       place());
            }
        }

        const char* GamepadName()
        {
            switch (menu_keys::GamepadKind())
            {
            case menu_keys::Kind::XInput:
                return "an Xbox one";
            case menu_keys::Kind::Sony:
                return "a joystick made by Sony";
            case menu_keys::Kind::Other:
                return "another joystick";
            case menu_keys::Kind::GInput:
                return "through GInput";
            case menu_keys::Kind::None:
                break;
            }
            return "unknown";
        }

        // The prompts in the menus follow the last thing that was touched.
        void WriteInput()
        {
            constexpr int kMostLines = 40;
            State& state = Current();
            const bool byGamepad = menu_keys::ByGamepad();
            if (std::exchange(state.wasByGamepad, byGamepad) == byGamepad || ++state.inputLines > kMostLines)
            {
                return;
            }
            if (byGamepad)
            {
                log::Info("Input: the gamepad, {}, with the buttons of {}", GamepadName(),
                          menu_keys::ButtonStyle() == menu_keys::Style::Xbox ? "Xbox" : "PlayStation");
            }
            else
            {
                log::Info("Input: the keyboard and the mouse");
            }
        }

        // Writes the speed of the game from time to time.
        void CountFrame()
        {
            constexpr float kLongestMs = 2000.0f; // another window in front of the game, or something that takes long
            constexpr float kWriteEveryMs = 5.0f * 60.0f * 1000.0f;
            State& state = Current();
            const Clock::time_point now = Clock::now();
            const Clock::time_point last = std::exchange(state.lastFrame, now);
            const float took = duration<float, std::milli>(now - last).count();
            const bool isNewWorld = std::exchange(state.countedWorlds, gNow.worlds) != gNow.worlds;
            if (took > kLongestMs)
            {
                constexpr int kMostLines = 40;
                if (last != Clock::time_point{} && !isNewWorld && ++state.stillLines <= kMostLines)
                {
                    log::Info("Speed: no frame for {:.1f} seconds", took / 1000.0f);
                }
                return;
            }
            ++state.counted;
            state.countedMs += took;
            state.slowestMs = std::max(state.slowestMs, took);
            if (state.countedMs < kWriteEveryMs)
            {
                return;
            }
            log::Info("Speed: {:.0f} frames a second, the slowest took {:.0f} ms. Models and textures of the world: {} of {} "
                      "MB. The game can still get {} MB of memory",
                      static_cast<float>(state.counted) * 1000.0f / state.countedMs, state.slowestMs,
                      CStreaming::ms_memoryUsed >> 20, CStreaming::ms_memoryAvailable >> 20,
                      Memory().ullAvailVirtual >> 20);
            state.counted = 0;
            state.countedMs = 0.0f;
            state.slowestMs = 0.0f;
        }

        void LookAtMemory()
        {
            constexpr seconds kEvery{5};
            constexpr std::array<unsigned int, 3> kSteps{400, 200, 100};
            State& state = Current();
            const Clock::time_point now = Clock::now();
            if (state.memoryStep >= kSteps.size() || now - state.lookedAtMemory < kEvery)
            {
                return;
            }
            state.lookedAtMemory = now;
            const auto free = static_cast<unsigned int>(Memory().ullAvailVirtual >> 20);
            if (free >= kSteps[state.memoryStep])
            {
                return;
            }
            while (state.memoryStep < kSteps.size() && free < kSteps[state.memoryStep])
            {
                ++state.memoryStep;
            }
            const crash::Room room = crash::FindRoom();
            log::Warning("Memory: the game can get only {} MB more, the largest piece is {} MB. When there is no more, it "
                         "crashes or loses textures",
                         room.free, room.largest);
        }

        // --- The world --------------------------------------------------------------------------------------

        void OnWorldBegins()
        {
            Current().phaseBefore = watch::SetPhase("loading the world");
            log::Info("World: the game begins to load number {}", gNow.worlds + 1);
        }

        void OnWorldReady()
        {
            State& state = Current();
            if (state.phaseBefore)
            {
                watch::SetPhase(std::exchange(state.phaseBefore, nullptr));
            }
            ++gNow.worlds;
            state.worldReadyAt = Clock::now();
            state.areScriptsWritten = false;
            const crash::Room room = crash::FindRoom();
            log::Info("World: number {} is there. The game can still get {} MB of memory, the largest piece is {} MB",
                      gNow.worlds, room.free, room.largest);
            WriteLoadedFiles();
            // Other mods may have come since the last time.
            hooks::Check();
            crash::Renew();
        }

        void WriteScriptsOnce()
        {
            constexpr seconds kAfter{10}; // most of them have started by then
            State& state = Current();
            if (!state.areScriptsWritten && Clock::now() - state.worldReadyAt > kAfter)
            {
                state.areScriptsWritten = true;
                WriteScripts();
            }
        }

        void OnFrame()
        {
            State& state = Current();
            if (gNow.frames == 0 && !state.isVideoWritten)
            {
                state.isVideoWritten = true;
                WriteVideo();
                WriteLoadedFiles();
            }
            TakeSnapshot();
            WriteChanges();
            WriteInput();
            CountFrame();
            LookAtMemory();
            WriteScriptsOnce();
        }

        // --- Reports ----------------------------------------------------------------------------------------

        // Takes no memory and asks the game nothing: see Snapshot.
        void Describe()
        {
            constexpr auto kLevel = log::Level::Crash;
            log::WriteSafely(kLevel, "The game was %s, %lu seconds after its start, in frame %u and world %d. Its screen: %s",
                             watch::CurrentPhase(), (GetTickCount() - gStartedAt) / 1000, gNow.frames, gNow.worlds,
                             gNow.screen);
            if (gNow.hasPlayer)
            {
                log::WriteSafely(kLevel,
                                 "The player was at %.0f, %.0f, %.0f in interior %d, vehicle %d, mission %s, cutscene %s",
                                 gNow.place[0], gNow.place[1], gNow.place[2], gNow.interior, gNow.vehicle,
                                 gNow.mission.text[0] ? gNow.mission.text.data() : "none",
                                 gNow.cutscene.text[0] ? gNow.cutscene.text.data() : "none");
            }
        }
    }

    void WriteBeginning()
    {
        gStartedAt = GetTickCount();
        crash::AddDescription(&Describe);

        SYSTEM_INFO system{};
        GetSystemInfo(&system);
        const MEMORYSTATUSEX memory = Memory();
        log::Info("Computer: {}, {}, {} threads, {} MB of memory", SystemName(), ProcessorName(), system.dwNumberOfProcessors,
                  memory.ullTotalPhys >> 20);
        // Two gigabytes are what a program of 32 bits gets by itself. Large Address Aware makes it four.
        log::Info("Program: {}. It can use {} MB of memory", DescribeProgram(), memory.ullTotalVirtual >> 20);
    }

    void Install()
    {
        // Direct3D is there, and Mod Loader and CLEO have loaded their plugins.
        plugin::Events::initRwEvent += []
        {
            Guarded("looking at the other mods", []
            {
                crash::Renew();
                Current().isVideoWritten = true;
                WriteVideo();
                WriteLoadedFiles();
                log::Info("Settings of the mod: {}", mod_settings::Describe());
            });
        };
        game_loop::AfterFrame("looking at the game", &OnFrame);

        plugin::Events::initGameEvent.before += [] { Guarded("looking at the new world", &OnWorldBegins); };
        plugin::Events::initGameEvent.after += [] { Guarded("looking at the new world", &OnWorldReady); };
        plugin::Events::reInitGameEvent.before += [] { Guarded("looking at the new world", &OnWorldBegins); };
        plugin::Events::reInitGameEvent.after += [] { Guarded("looking at the new world", &OnWorldReady); };

        // The game tries again and again to get Direct3D back while another program has the screen.
        plugin::Events::d3dLostEvent += [] { WriteDevice(true); };
        plugin::Events::d3dResetEvent += [] { WriteDevice(false); };
    }
}
