#include "games/sa/StartupLoad.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CAudioEngine.h>
#include <CGame.h>
#include <C_PcSave.h>
#include <CLoadingScreen.h>
#include <CMenuManager.h>
#include <extensions/Screen.h>

#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "core/Guard.h"
#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Painter.h"
#include "games/sa/GameLoop.h"
#include "games/sa/GameStart.h"
#include "games/sa/Hooks.h"
#include "games/sa/LoadingView.h"
#include "games/sa/ModSettings.h"
#include "games/sa/Multiplayer.h"
#include "games/sa/Panorama.h"
#include "games/sa/PauseMenu.h"
#include "games/sa/SaveInfo.h"

namespace parallax::sa::startup
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr int kSaveSlotCount = 8;
        constexpr int kGameStateFrontEndIdle = 7; // eGameState: the stock start menu is running

        // CLoadingScreen::DoPCTitleFadeOut holds the title picture for 200 frames, then fades it to black
        // before the stock start menu appears.
        constexpr std::uintptr_t kTitleFadeOut = 0x590990;
        // CLoadingScreen::DoPCScreenChange switches the loading screen to the next picture, with a fade.
        constexpr std::uintptr_t kLoadingScreenChange = 0x590AC0;
        // CLoadingScreen::RenderSplash draws the picture of the loading screen.
        constexpr std::uintptr_t kRenderSplash = 0x58FF60;
        // The game counts the steps of its loading up to this number.
        constexpr int kAllChunks = 140;

        enum class Decision
        {
            Pending,
            Panorama,
            SimpleMenu,
            StockMenu,
        };

        Decision gDecision = Decision::Pending;
        bool gLoadRequested = false;
        bool gHoldTitleScreen = false;
        int gFirstChunk = 0; // where the count stood when the title picture became the loading screen
        Clock::time_point gLoadRequestedAt;

        // A function-local static for the same reason as the hooks below.
        std::vector<SaveSlot>& FoundSaves()
        {
            static std::vector<SaveSlot> saves;
            return saves;
        }

        // Hooks are function-local statics for the same reason as in Panorama.cpp: not globals.
        SafetyHookInline& TitleFadeOutHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        // Function-local static for the same reason as in Panorama.cpp: the hook must not be a global.
        SafetyHookInline& LoadingScreenChangeHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        SafetyHookInline& RenderSplashHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        // The title picture says how far the loading is, with the same line as the mod's own loading screen.
        void __cdecl RenderSplash()
        {
            RenderSplashHook().ccall<void>();
            if (!gHoldTitleScreen)
            {
                return;
            }
            const bool isLeaving = CLoadingScreen::m_bFading && CLoadingScreen::m_bFadeOutCurrSplashToBlack;
            const float left = isLeaving ? 1.0f - static_cast<float>(static_cast<unsigned char>(CLoadingScreen::m_FadeAlpha)) / 255.0f
                                         : 1.0f;
            const float share = static_cast<float>(CLoadingScreen::m_numChunksLoaded - gFirstChunk) /
                                static_cast<float>(std::max(1, kAllChunks - gFirstChunk));
            const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
            render::Painter painter(canvas);
            loading_view::DrawLine(painter, share, left);
        }

        // While the startup world loads, the loading screen stays on the title picture (the first one,
        // with the copyright notice) instead of switching to the next artwork every few seconds.
        // Each switch also stops loading for its fade animation, so skipping them saves time.
        void __cdecl LoadingScreenChange(unsigned int isLastOne)
        {
            const bool titleIsShown = CLoadingScreen::m_currDisplayedSplash >= 0;
            if (gHoldTitleScreen && titleIsShown && !isLastOne)
            {
                return;
            }
            if (gHoldTitleScreen && isLastOne)
            {
                // The title fade-in at startup leaves this flag set. With it, the last change first cuts
                // to black and then fades the title back in; without it, the title fades out to black.
                CLoadingScreen::m_bFadeInNextSplashFromBlack = false;
            }
            LoadingScreenChangeHook().ccall<void>(isLastOne);
        }

        long long MillisecondsSinceRequest()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - gLoadRequestedAt).count();
        }

        // The game's own getter for "GTA San Andreas User Files" (0x744FB0). Mods that move
        // the user files folder hook this function, so asking the game keeps them working.
        std::filesystem::path UserFilesDirectory()
        {
            const char* path = plugin::CallAndReturn<char*, 0x744FB0>();
            if (!path)
            {
                log::Warning("The game did not report a user files folder");
                return {};
            }

            // The game's path is in the Windows ANSI code page; std::filesystem::path converts it correctly.
            std::filesystem::path directory(path);
            log::Info("Looking for saves in {}", log::ToUtf8(directory));
            return directory;
        }

        std::filesystem::path SaveFile(const std::filesystem::path& directory, int slot)
        {
            return directory / std::format("GTASAsf{}.b", slot);
        }

        // Every save there is, the one written last first.
        std::vector<SaveSlot> FindSaves(const std::filesystem::path& directory)
        {
            struct File
            {
                int slot;
                std::filesystem::file_time_type time;
            };
            std::vector<File> files;
            const int last = game_start::CanAutosave() ? game_start::kAutosaveSlot : kSaveSlotCount;
            for (int slot = 1; slot <= last; ++slot)
            {
                std::error_code error;
                const auto time = std::filesystem::last_write_time(SaveFile(directory, slot), error);
                if (!error) // otherwise the slot is empty
                {
                    files.push_back({slot, time});
                }
            }
            std::ranges::stable_sort(files, std::ranges::greater{}, &File::time);

            std::vector<SaveSlot> saves;
            for (const File& file : files)
            {
                saves.push_back({file.slot, save::Read(SaveFile(directory, file.slot))});
            }
            return saves;
        }

        // Requests a new game, as the stock menu's New Game does. Called at the end of the title screen,
        // so no frame of the stock start menu is ever drawn: the title stays until loading takes over.
        void StartPanoramaWorld()
        {
            if (gLoadRequested)
            {
                return;
            }
            log::Info("Starting the panorama world: a new game with the story on hold");

            // What the stock menu does for New Game: the game leaves the menu and loads a new world.
            game_start::PrepareNewWorld();

            gLoadRequested = true;
            gHoldTitleScreen = true;
            gFirstChunk = CLoadingScreen::m_numChunksLoaded;
            gLoadRequestedAt = Clock::now();
        }

        // Decides once, at the end of the title screen, whether startup goes into the panorama.
        Decision Decide()
        {
            if (gDecision != Decision::Pending)
            {
                return gDecision;
            }

            // SA-MP loads a world itself and connects it to the server.
            if (multiplayer::IsActive())
            {
                return gDecision = Decision::StockMenu;
            }

            // Holding Ctrl at startup keeps the stock start menu, for testing and as an escape hatch.
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
            {
                log::Info("Ctrl held at startup: showing the stock start menu");
                return gDecision = Decision::StockMenu;
            }

            // Continue will load the most recent save, and the panorama follows its town, time and weather.
            // The panorama itself doesn't need a save.
            Refresh();
            if (const std::optional<save::Info>& recent = MostRecentSave())
            {
                log::Info("Most recent save: slot {}, \"{}\", {:02}:{:02}, weather {}{}", *MostRecentSaveSlot(),
                          recent->name, recent->hour, recent->minute, recent->weather,
                          recent->inInterior ? ", indoors" : "");
            }
            else if (MostRecentSaveSlot())
            {
                log::Info("Most recent save: slot {} (its details could not be read)", *MostRecentSaveSlot());
            }

            if (!mod_settings::Panorama())
            {
                if (!pause_menu::ReplacesStockPages())
                {
                    log::Warning("The simple start menu is unavailable: showing the stock one");
                    return gDecision = Decision::StockMenu;
                }
                log::Info("Showing the simple start menu, without the panorama");
                return gDecision = Decision::SimpleMenu;
            }

            if (!panorama::PrepareWorld())
            {
                log::Warning("The panorama is unavailable: showing the stock start menu");
                return gDecision = Decision::StockMenu;
            }
            return gDecision = Decision::Panorama;
        }

        // What the game does at the end of the title screen, without the 200 frames in which it only holds the picture:
        // for the simple menu there is nothing to wait for.
        void FadeTitleOut()
        {
            constexpr int kFrames = 50;
            CLoadingScreen::m_bFadeInNextSplashFromBlack = true;
            CLoadingScreen::m_currDisplayedSplash = 0; // the title picture
            CLoadingScreen::m_bFading = true;
            for (int frame = kFrames; frame > 0; --frame)
            {
                CLoadingScreen::m_FadeAlpha = static_cast<char>(frame * 5);
                CLoadingScreen::DisplayPCScreen();
            }
        }

        // Replaces the title screen's fade-out. For the panorama the title stays on at full brightness:
        // it becomes the loading screen, and the stock start menu is never drawn.
        void __cdecl TitleFadeOut()
        {
            Decision decision = Decision::StockMenu;
            Guarded("looking for the start menu", [&decision] { decision = Decide(); });
            if (decision == Decision::SimpleMenu)
            {
                FadeTitleOut();
                return;
            }
            if (decision == Decision::StockMenu)
            {
                TitleFadeOutHook().ccall<void>();
                return;
            }
            CLoadingScreen::m_FadeAlpha = static_cast<char>(255);
            CLoadingScreen::m_bFading = false;
            FrontEndMenuManager.m_bShutDownFrontEndRequested = true; // CMenuManager::m_bDontDrawFrontEnd
            // The title screen has just asked for the menu to open on the next frame. Without a menu frame
            // that request would reach the game and open the pause menu, so withdraw it.
            FrontEndMenuManager.m_bStartUpFrontEndRequested = false; // CMenuManager::m_bActivateMenuNextFrame
            StartPanoramaWorld();
        }
    }

    void Install()
    {
        if (!hooks::Create(TitleFadeOutHook(), kTitleFadeOut, reinterpret_cast<void*>(&TitleFadeOut),
                           "CLoadingScreen::DoPCTitleFadeOut"))
        {
            log::Warning("Couldn't hook the title screen: the stock start menu will flash before the panorama");
        }

        if (!hooks::Create(LoadingScreenChangeHook(), kLoadingScreenChange, reinterpret_cast<void*>(&LoadingScreenChange),
                           "CLoadingScreen::DoPCScreenChange"))
        {
            log::Warning("Couldn't hook the loading screen: it will switch pictures as usual");
        }

        if (!hooks::Create(RenderSplashHook(), kRenderSplash, reinterpret_cast<void*>(&RenderSplash),
                           "CLoadingScreen::RenderSplash"))
        {
            log::Warning("Couldn't hook the picture of the loading screen: it won't show how far it is");
        }

        plugin::Events::menuDrawingEvent += []
        {
            static bool handled = false;
            if (!handled && gGameState == kGameStateFrontEndIdle)
            {
                handled = true;
                // Only reached when the title screen hook is missing: start from the first menu frame.
                if (Decide() == Decision::Panorama && !gLoadRequested)
                {
                    CLoadingScreen::RenderSplash(); // Keep the title picture on screen for this frame.
                    StartPanoramaWorld();
                }
            }
        };

        // InitialiseGame loads the world for a new game or a save. Timing it splits the startup into
        // "leaving the menu", "loading the world" and "the first frames".
        plugin::Events::initGameEvent.before += []
        {
            if (gLoadRequested)
            {
                log::Info("Loading the world: started {} ms after the request", MillisecondsSinceRequest());
            }
        };
        plugin::Events::initGameEvent.after += []
        {
            if (gLoadRequested)
            {
                log::Info("Loading the world: finished {} ms after the request", MillisecondsSinceRequest());
            }
        };

        game_loop::AfterFrame("starting the world behind the start menu", []
        {
            static bool reported = false;
            if (gLoadRequested && !reported)
            {
                reported = true;
                log::Info("World ready in {} ms", MillisecondsSinceRequest());
                gHoldTitleScreen = false;
                panorama::OnWorldReady();
            }
        });
    }

    bool UsesSimpleMenu()
    {
        return gDecision == Decision::SimpleMenu;
    }

    bool SwitchToPanorama()
    {
        if (!UsesSimpleMenu() || !panorama::PrepareWorld())
        {
            return false;
        }
        gDecision = Decision::Panorama;
        StartPanoramaWorld();
        FrontEndMenuManager.m_bShutDownFrontEndRequested = true; // CMenuManager::m_bDontDrawFrontEnd
        return true;
    }

    void HideLoadingScreen()
    {
        // Every step of the loading asks the loading screen for a new frame. One that has ended draws none, and the mod's own
        // one is there instead (see Loading.h).
        CLoadingScreen::Shutdown();
        // The game starts the tune right before it loads and stops it afterwards. From the first frame of the world on, the
        // camera sets this volume again, together with its fade.
        AudioEngine.ServiceLoadingTune(0.0f);
    }

    const std::vector<SaveSlot>& Saves()
    {
        return FoundSaves();
    }

    void Refresh()
    {
        FoundSaves() = FindSaves(UserFilesDirectory());
        log::Info("Saves found: {}", FoundSaves().size());
    }

    bool Delete(int slot)
    {
        const std::filesystem::path directory = UserFilesDirectory();
        if (directory.empty())
        {
            return false;
        }
        // Unlike std::filesystem::remove, the shell can use the Recycle Bin, so a wrong answer can be undone.
        std::wstring file = SaveFile(directory, slot).wstring();
        file += L'\0'; // a list of files that ends with an empty name
        SHFILEOPSTRUCTW operation{};
        operation.wFunc = FO_DELETE;
        operation.pFrom = file.c_str();
        operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
        const int error = SHFileOperationW(&operation);
        const bool deleted = error == 0 && !operation.fAnyOperationsAborted;
        if (deleted)
        {
            log::Info("Save slot {} moved to the Recycle Bin", slot);
        }
        else
        {
            log::Warning("Couldn't delete save slot {} (error {})", slot, error);
        }
        PcSaveHelper.PopulateSlotInfo(); // the stock menu at save points keeps a list of its own
        Refresh();
        return deleted;
    }

    std::optional<int> MostRecentSaveSlot()
    {
        return FoundSaves().empty() ? std::nullopt : std::optional(FoundSaves().front().slot);
    }

    const std::optional<save::Info>& MostRecentSave()
    {
        static const std::optional<save::Info> none;
        return FoundSaves().empty() ? none : FoundSaves().front().info;
    }
}
