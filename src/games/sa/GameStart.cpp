#include "games/sa/GameStart.h"

#include <plugin.h>
#include <CGame.h>
#include <CGenericGameStorage.h>
#include <CMenuManager.h>
#include <RenderWare.h>

#include "core/Log.h"

namespace parallax::sa::game_start
{
    namespace
    {
        constexpr int kSlotCount = 8;

        // What the stock menu does before any new world: resets radio and stats, and sets
        // CMenuManager::m_bStartGameLoading. On the next frame the main loop sees that flag, stops the
        // current game and restarts.
        void RequestRestart()
        {
            PrepareNewWorld();
            FrontEndMenuManager.m_bShutDownFrontEndRequested = true; // CMenuManager::m_bDontDrawFrontEnd
        }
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
        if (slot < 1 || slot > kSlotCount)
        {
            log::Warning("No save slot {}", slot);
            return false;
        }

        // Checks the file and remembers its name for the loader. The game's slots count from 0.
        const int index = slot - 1;
        if (!CGenericGameStorage::CheckSlotDataValid(index, false))
        {
            log::Warning("Save slot {} is empty or damaged", slot);
            return false;
        }

        log::Info("Loading save slot {}", slot);
        FrontEndMenuManager.m_nSelectedSaveGame = static_cast<char>(index);
        RequestRestart();
        // CMenuManager::m_bLoadingData: the restart loads the save instead of starting a new game.
        FrontEndMenuManager.m_bWantToLoad = true;
        return true;
    }

    void StartNewGame()
    {
        log::Info("Starting a new game");
        RequestRestart();
    }

    void QuitToDesktop()
    {
        log::Info("Quitting the game");
        RsGlobal.quit = true;
    }
}
