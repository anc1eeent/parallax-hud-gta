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
        void RequestLoad()
        {
            // Holding Ctrl at startup keeps the stock start menu, for testing and as an escape hatch.
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
            {
                log::Info("Ctrl held at startup: showing the stock start menu");
                return;
            }

            const std::optional<int> slot = FindMostRecentSaveSlot();
            if (!slot)
            {
                log::Info("No save found: showing the stock start menu");
                return;
            }

            log::Info("Loading the most recent save: slot {}", *slot);

            // The same state the stock menu reaches after Load Game -> slot -> Yes. On the next
            // frames the game's own CMenuManager::ProcessFileActions validates the slot and starts loading.
            FrontEndMenuManager.m_nSelectedSaveGame = static_cast<char>(*slot - 1);
            FrontEndMenuManager.m_nCurrentMenuPage = static_cast<char>(MENUPAGE_LOAD_FIRST_SAVE);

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
                RequestLoad();
            }
        };

        plugin::Events::gameProcessEvent += []
        {
            static bool reported = false;
            if (gLoadRequested && !reported)
            {
                reported = true;
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - gLoadRequestedAt);
                log::Info("Save loaded in {} ms", elapsed.count());
            }
        };
    }
}
