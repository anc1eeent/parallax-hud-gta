#include "games/sa/GameStart.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <C_PcSave.h>
#include <CGame.h>
#include <CGangWars.h>
#include <CGenericGameStorage.h>
#include <CMenuManager.h>
#include <CPickups.h>
#include <CTheZones.h>
#include <RenderWare.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include "core/Guard.h"
#include "core/Log.h"
#include "games/sa/GameLoop.h"
#include "games/sa/Hooks.h"

namespace parallax::sa::game_start
{
    namespace
    {
        constexpr int kSlotCount = 8;

        // The game loads a save by its number, from lists with eight places. For the autosave these two get its file
        // instead: GenericLoad reads a save and builds the world, and asks OpenFileForReading for the file.
        constexpr std::uintptr_t kGenericLoad = 0x5D17B0;
        constexpr std::uintptr_t kOpenFileForReading = 0x5D0D20;
        constexpr std::size_t kLongestName = 256; // of CGenericGameStorage::ms_ValidSaveName

        // Both have the same length, so what the game has room for with its own saves is enough.
        constexpr std::string_view kAutosaveFile = "GTASAsf9.b";
        constexpr std::string_view kUnfinishedFile = "GTASAsf9.t";

        bool gCanAutosave = false;
        bool gLoadsAutosave = false; // the next save that the game loads is the autosave
        bool gIsLoading = false;     // GenericLoad runs
        bool gOpenedAutosave = false;

        // Function-local statics for the same reason as in Panorama.cpp: hooks must not be globals.
        SafetyHookInline& GenericLoadHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& OpenFileForReadingHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        // A file beside the game's saves, in the letters of the game's own paths. Empty if the game can't use it.
        std::string UserFile(std::string_view name)
        {
            const char* folder = plugin::CallAndReturn<char*, 0x744FB0>(); // see StartupLoad.cpp
            if (!folder || !*folder)
            {
                log::Warning("The game did not report a user files folder");
                return {};
            }
            std::string path = std::string(folder) + '\\' + std::string(name);
            if (path.size() >= kLongestName)
            {
                log::Warning("The path of the user files folder is too long for an autosave");
                return {};
            }
            return path;
        }

        bool __cdecl OpenFileForReading(char* name, int slot)
        {
            if (gLoadsAutosave && gIsLoading)
            {
                static char file[kLongestName];
                bool ready = false;
                Guarded("finding the autosave", [&ready]
                {
                    const std::string path = UserFile(kAutosaveFile);
                    std::memcpy(file, path.c_str(), path.size() + 1);
                    ready = !path.empty();
                });
                if (!ready)
                {
                    return false; // never another save in its place
                }
                gOpenedAutosave = true;
                return OpenFileForReadingHook().ccall<bool>(file, 0);
            }
            return OpenFileForReadingHook().ccall<bool>(name, slot);
        }

        bool __cdecl GenericLoad(bool* flag)
        {
            gIsLoading = true;
            gOpenedAutosave = false;
            const bool loaded = GenericLoadHook().ccall<bool>(flag);
            gIsLoading = false;
            if (gLoadsAutosave)
            {
                gLoadsAutosave = false;
                Guarded("reporting the autosave", [loaded]
                {
                    if (!loaded || !gOpenedAutosave)
                    {
                        log::Error("The autosave wasn't loaded: {}", gOpenedAutosave ? "the game couldn't read it"
                                                                                     : "the game didn't open its file");
                    }
                });
            }
            return loaded;
        }

        // Scripts of CLEO keep what they save under the number of the chosen slot. The autosave has a number of its own
        // there, too. The game's menu doesn't know it, so it goes away as soon as nobody needs it.
        void ForgetAutosaveSlot()
        {
            if (FrontEndMenuManager.m_nSelectedSaveGame == kAutosaveSlot - 1 && !FrontEndMenuManager.m_bWantToLoad &&
                !FrontEndMenuManager.m_bGameNotLoaded)
            {
                FrontEndMenuManager.m_nSelectedSaveGame = 0;
            }
        }

        // Checks the file and remembers its name for the loader. The game's slots count from 0.
        bool CanLoad(int slot)
        {
            if (slot != kAutosaveSlot)
            {
                return CGenericGameStorage::CheckSlotDataValid(slot - 1, false);
            }
            std::string path = UserFile(kAutosaveFile);
            return !path.empty() && CGenericGameStorage::CheckDataNotCorrupt(0, path.data());
        }

        // What the stock menu does before any new world: resets radio and stats, and sets
        // CMenuManager::m_bStartGameLoading. On the next frame the main loop sees that flag, stops the
        // current game and restarts.
        void RequestRestart()
        {
            PrepareNewWorld();
            FrontEndMenuManager.m_bShutDownFrontEndRequested = true; // CMenuManager::m_bDontDrawFrontEnd
        }
    }

    void Install()
    {
        gCanAutosave = hooks::Create(OpenFileForReadingHook(), kOpenFileForReading,
                                     reinterpret_cast<void*>(&OpenFileForReading),
                                     "CGenericGameStorage::OpenFileForReading") &&
                       hooks::Create(GenericLoadHook(), kGenericLoad, reinterpret_cast<void*>(&GenericLoad),
                                     "CGenericGameStorage::GenericLoad");
        if (!gCanAutosave)
        {
            log::Warning("Couldn't hook the loading of saves: there is no autosave");
        }
        game_loop::AfterFrame("forgetting the slot of the autosave", &ForgetAutosaveSlot);
    }

    bool CanAutosave()
    {
        return gCanAutosave;
    }

    void PrepareNewWorld()
    {
        CGame::bMissionPackGame = false;
        const char station = FrontEndMenuManager.m_nPrefsRadioStation;
        FrontEndMenuManager.DoSettingsBeforeStartingAGame();
        // 0 is the police and ambulance radio: the menu picks it up when opened in such a vehicle, but the
        // player can't choose it, so then the game's random station stays.
        if (station > 0)
        {
            FrontEndMenuManager.m_nPrefsRadioStation = station;
        }
    }

    bool LoadSave(int slot)
    {
        const bool isAutosave = slot == kAutosaveSlot && gCanAutosave;
        if (!isAutosave && (slot < 1 || slot > kSlotCount))
        {
            log::Warning("No save slot {}", slot);
            return false;
        }
        if (!CanLoad(slot))
        {
            log::Warning("Save slot {} is empty or damaged", slot);
            return false;
        }

        log::Info("Loading save slot {}{}", slot, isAutosave ? ", the autosave" : "");
        gLoadsAutosave = isAutosave;
        FrontEndMenuManager.m_nSelectedSaveGame = static_cast<char>(slot - 1);
        if (FrontEndMenuManager.m_bGameNotLoaded)
        {
            // In the start menu there is no game to stop yet. As the stock menu does it: only leave, and the game then
            // loads its world with the save.
            CGame::bMissionPackGame = false;
            FrontEndMenuManager.m_bShutDownFrontEndRequested = true; // CMenuManager::m_bDontDrawFrontEnd
        }
        else
        {
            RequestRestart();
        }
        // CMenuManager::m_bLoadingData: the restart loads the save instead of starting a new game.
        FrontEndMenuManager.m_bWantToLoad = true;
        return true;
    }

    bool SaveGame(int slot)
    {
        if (slot < 1 || slot > kSlotCount)
        {
            log::Warning("No save slot {}", slot);
            return false;
        }
        const int index = slot - 1;
        FrontEndMenuManager.m_nSelectedSaveGame = static_cast<char>(index);
        // plugin-sdk names this well for the other calls, but here true means an error (0x619060).
        const bool failed = PcSaveHelper.SaveSlot(index);
        PcSaveHelper.PopulateSlotInfo(); // the game's own list of saves
        if (failed)
        {
            log::Error("The game couldn't write save slot {}", slot);
            return false;
        }
        log::Info("Saved into slot {}", slot);
        return true;
    }

    bool Autosave()
    {
        const std::string unfinished = UserFile(kUnfinishedFile);
        const std::string finished = UserFile(kAutosaveFile);
        if (unfinished.empty() || finished.empty())
        {
            return false;
        }

        // From what the game does before it saves: the rest of it lets six hours pass and ends a gang war.
        if (CGangWars::bGangWarsActive)
        {
            CTheZones::FillZonesWithGangColours(false); // or the territories could be missing in the save
        }
        CPickups::RemovePickupObjects(); // they come back by themselves

        // The game writes to the name that it has made last.
        const std::string nameBefore = CGenericGameStorage::ms_ValidSaveName;
        const char slotBefore = FrontEndMenuManager.m_nSelectedSaveGame;
        std::memcpy(CGenericGameStorage::ms_ValidSaveName, unfinished.c_str(), unfinished.size() + 1);
        FrontEndMenuManager.m_nSelectedSaveGame = static_cast<char>(kAutosaveSlot - 1); // see ForgetAutosaveSlot()
        CGenericGameStorage::ms_bFailed = false;
        const bool written = CGenericGameStorage::GenericSave(0) && !CGenericGameStorage::ms_bFailed;
        FrontEndMenuManager.m_nSelectedSaveGame = slotBefore;
        std::memcpy(CGenericGameStorage::ms_ValidSaveName, nameBefore.c_str(), nameBefore.size() + 1);

        if (!written)
        {
            log::Error("The game couldn't write the autosave");
            DeleteFileA(unfinished.c_str());
            return false;
        }
        // Only a whole file takes the place of the one before.
        if (!MoveFileExA(unfinished.c_str(), finished.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            log::Error("The autosave couldn't take its name (error {})", GetLastError());
            DeleteFileA(unfinished.c_str());
            return false;
        }
        log::Info("Autosaved");
        return true;
    }

    void StartNewGame()
    {
        gLoadsAutosave = false;
        log::Info("Starting a new game");
        RequestRestart();
    }

    void QuitToDesktop()
    {
        log::Info("Quitting the game");
        RsGlobal.quit = true;
    }
}
