#include "games/sa/StartupLoad.h"

#include <plugin.h>
#include <CGame.h>
#include <CMenuManager.h>

#include <chrono>
#include <filesystem>
#include <format>
#include <optional>
#include <system_error>

#include "core/Log.h"
#include "games/sa/Panorama.h"

namespace parallax::sa::startup
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr int kSaveSlotCount = 8;
        constexpr int kGameStateFrontEndIdle = 7; // eGameState: the stock start menu is running

        bool gLoadRequested = false;
        Clock::time_point gLoadRequestedAt;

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

        // Returns the slot (1-8) whose save file was written last, or nothing if there are no saves.
        std::optional<int> FindMostRecentSaveSlot()
        {
            const std::filesystem::path directory = UserFilesDirectory();

            std::optional<int> newestSlot;
            std::filesystem::file_time_type newestTime;
            for (int slot = 1; slot <= kSaveSlotCount; ++slot)
            {
                std::error_code error;
                const auto time = std::filesystem::last_write_time(directory / std::format("GTASAsf{}.b", slot), error);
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

        // Runs on the first frame of the stock start menu.
        void RequestPanoramaWorld()
        {
            // Holding Ctrl at startup keeps the stock start menu, for testing and as an escape hatch.
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
            {
                log::Info("Ctrl held at startup: showing the stock start menu");
                return;
            }

            // Continue will load this save. The panorama itself doesn't need one.
            if (const std::optional<int> slot = FindMostRecentSaveSlot())
            {
                log::Info("Most recent save: slot {}", *slot);
            }
            else
            {
                log::Info("No save found");
            }

            if (!panorama::PrepareWorld())
            {
                log::Warning("The panorama is unavailable: showing the stock start menu");
                return;
            }

            log::Info("Starting the panorama world: a new game with the story on hold");

            // What the stock menu does for New Game: the game leaves the menu and loads a new world.
            CGame::bMissionPackGame = false;
            FrontEndMenuManager.DoSettingsBeforeStartingAGame();

            gLoadRequested = true;
            gLoadRequestedAt = Clock::now();
        }
    }

    void Install()
    {
        plugin::Events::menuDrawingEvent += []
        {
            static bool handled = false;
            if (!handled && gGameState == kGameStateFrontEndIdle)
            {
                handled = true;
                RequestPanoramaWorld();
            }
        };

        plugin::Events::gameProcessEvent += []
        {
            static bool reported = false;
            if (gLoadRequested && !reported)
            {
                reported = true;
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - gLoadRequestedAt);
                log::Info("World ready in {} ms", elapsed.count());
                panorama::OnWorldReady();
            }
        };
    }
}
