#include "games/sa/StartupLoad.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CGame.h>
#include <CLoadingScreen.h>
#include <CMenuManager.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <system_error>

#include "core/Log.h"
#include "games/sa/Panorama.h"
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

        enum class Decision
        {
            Pending,
            Panorama,
            StockMenu,
        };

        Decision gDecision = Decision::Pending;
        std::optional<int> gMostRecentSlot;
        std::optional<save::Info> gMostRecentSave;
        bool gLoadRequested = false;
        bool gHoldTitleScreen = false;
        Clock::time_point gLoadRequestedAt;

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

        // Returns the slot (1-8) whose save file was written last, or nothing if there are no saves.
        std::optional<int> FindMostRecentSaveSlot(const std::filesystem::path& directory)
        {
            std::optional<int> newestSlot;
            std::filesystem::file_time_type newestTime;
            for (int slot = 1; slot <= kSaveSlotCount; ++slot)
            {
                std::error_code error;
                const auto time = std::filesystem::last_write_time(SaveFile(directory, slot), error);
                if (error)
                {
                    continue; // The slot is empty.
                }
                if (!newestSlot || time > newestTime)
                {
                    newestSlot = slot;
                    newestTime = time;
                }
            }
            return newestSlot;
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
            CGame::bMissionPackGame = false;
            FrontEndMenuManager.DoSettingsBeforeStartingAGame();

            gLoadRequested = true;
            gHoldTitleScreen = true;
            gLoadRequestedAt = Clock::now();
        }

        // Decides once, at the end of the title screen, whether startup goes into the panorama.
        Decision Decide()
        {
            if (gDecision != Decision::Pending)
            {
                return gDecision;
            }

            // Holding Ctrl at startup keeps the stock start menu, for testing and as an escape hatch.
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
            {
                log::Info("Ctrl held at startup: showing the stock start menu");
                return gDecision = Decision::StockMenu;
            }

            // Continue will load this save, and the panorama follows its town, time and weather.
            // The panorama itself doesn't need a save.
            const std::filesystem::path directory = UserFilesDirectory();
            gMostRecentSlot = FindMostRecentSaveSlot(directory);
            if (gMostRecentSlot)
            {
                gMostRecentSave = save::Read(SaveFile(directory, *gMostRecentSlot));
                if (gMostRecentSave)
                {
                    log::Info("Most recent save: slot {}, \"{}\", {:02}:{:02}, weather {}{}", *gMostRecentSlot,
                              gMostRecentSave->name, gMostRecentSave->hour, gMostRecentSave->minute,
                              gMostRecentSave->weather, gMostRecentSave->inInterior ? ", indoors" : "");
                }
                else
                {
                    log::Info("Most recent save: slot {} (its details could not be read)", *gMostRecentSlot);
                }
            }
            else
            {
                log::Info("No save found");
            }

            if (!panorama::PrepareWorld())
            {
                log::Warning("The panorama is unavailable: showing the stock start menu");
                return gDecision = Decision::StockMenu;
            }
            return gDecision = Decision::Panorama;
        }

        // Replaces the title screen's fade-out. For the panorama the title stays on at full brightness:
        // it becomes the loading screen, and the stock start menu is never drawn.
        void __cdecl TitleFadeOut()
        {
            if (Decide() != Decision::Panorama)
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
        TitleFadeOutHook() = safetyhook::create_inline(reinterpret_cast<void*>(kTitleFadeOut),
                                                       reinterpret_cast<void*>(&TitleFadeOut));
        if (!TitleFadeOutHook())
        {
            log::Warning("Couldn't hook the title screen: the stock start menu will flash before the panorama");
        }

        LoadingScreenChangeHook() = safetyhook::create_inline(reinterpret_cast<void*>(kLoadingScreenChange),
                                                              reinterpret_cast<void*>(&LoadingScreenChange));
        if (!LoadingScreenChangeHook())
        {
            log::Warning("Couldn't hook the loading screen: it will switch pictures as usual");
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

        plugin::Events::gameProcessEvent += []
        {
            static bool reported = false;
            if (gLoadRequested && !reported)
            {
                reported = true;
                log::Info("World ready in {} ms", MillisecondsSinceRequest());
                gHoldTitleScreen = false;
                panorama::OnWorldReady();
            }
        };
    }

    std::optional<int> MostRecentSaveSlot()
    {
        return gMostRecentSlot;
    }

    const std::optional<save::Info>& MostRecentSave()
    {
        return gMostRecentSave;
    }
}
