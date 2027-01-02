#include "games/sa/VideoSettings.h"

// For GetModuleHandleW. The min and max macros of <windows.h> would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <plugin.h>
#include <CMenuManager.h>
#include <CPostEffects.h>
#include <RenderWare.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <tuple>
#include <vector>

#include "core/Log.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameLoop.h"
#include "games/sa/ModeList.h"

namespace parallax::sa::video_settings
{
    namespace
    {
        // char** GetVideoModeList(): one entry per video mode, nullptr for modes the game doesn't offer
        // (too small, windowed, an unusual shape). At startup the game only accepts a saved mode that is
        // in this list, so the settings screen must not offer any other.
        constexpr std::uintptr_t kGetVideoModeList = 0x745AF0;
        // Where the game keeps the list once it is made: char**.
        constexpr std::uintptr_t kVideoModeList = 0xC920D0;
        // void SetVideoMode(int mode): changes the mode and updates everything that depends on its size.
        constexpr std::uintptr_t kSetVideoMode = 0x745C70;

        // The game numbers anti-aliasing levels from 1, which means off.
        constexpr int kAntiAliasingOff = 1;
        constexpr int kMaxAntiAliasing = 4;

        struct Resolution
        {
            int mode; // the game's number for it, the one saved in gta_sa.set
            int width;
            int height;
            int depth;
            int refreshRate;
        };

        bool ReadMode(int mode, Resolution& resolution)
        {
            RwVideoMode info{};
            if (mode < 0 || mode >= RwEngineGetNumVideoModes() || !RwEngineGetVideoModeInfo(&info, mode))
            {
                return false;
            }
            resolution = {mode, info.width, info.height, info.depth, info.refRate};
            return true;
        }

        char**& ListOfGame()
        {
            return *reinterpret_cast<char***>(kVideoModeList);
        }

        bool IsListSound()
        {
            return mode_list::IsSound(ListOfGame(), RwEngineGetNumVideoModes());
        }

        // The modes that the game offers, or null if something has written over its list: then only the one in use is known.
        const char* const* OfferedModes()
        {
            if (IsListSound())
            {
                return plugin::CallAndReturn<char**, kGetVideoModeList>();
            }
            log::Warning("Resolution: the game's list is damaged (0x{:08X}), so only the resolution in use is shown",
                         reinterpret_cast<std::uintptr_t>(ListOfGame()));
            return nullptr;
        }

        // The game frees the list on its way out, and would crash with a damaged one. The program ends right afterwards, so
        // nothing is lost if the list stays.
        void ForgetDamagedList()
        {
            if (!IsListSound())
            {
                log::Warning("Another mod has written over the game's list of resolutions (0x{:08X}). It isn't freed now, "
                             "because that would crash the game",
                             reinterpret_cast<std::uintptr_t>(ListOfGame()));
                ListOfGame() = nullptr;
            }
        }

        // The same size can be in the game's list several times, with other color depths or refresh
        // rates. The player sees each size once: the mode in use if it has that size, else the best one.
        std::vector<Resolution> ListResolutions(int modeInUse)
        {
            std::vector<Resolution> list;
            const char* const* offered = OfferedModes();
            for (int mode = 0; mode < RwEngineGetNumVideoModes(); ++mode)
            {
                // A mode chosen outside the game's list (a windowed one, say) is still shown while in use.
                Resolution resolution{};
                if (((offered && offered[mode]) || mode == modeInUse) && ReadMode(mode, resolution))
                {
                    list.push_back(resolution);
                }
            }

            // Within one size, the mode to keep comes first.
            std::ranges::sort(list, [modeInUse](const Resolution& a, const Resolution& b) {
                return std::tuple(a.width, a.height, a.mode != modeInUse, -a.depth, -a.refreshRate) <
                       std::tuple(b.width, b.height, b.mode != modeInUse, -b.depth, -b.refreshRate);
            });
            const auto repeated = std::ranges::unique(list, [](const Resolution& a, const Resolution& b) {
                return a.width == b.width && a.height == b.height;
            });
            list.erase(repeated.begin(), repeated.end());
            return list;
        }

        // The list changes only with the mode in use, so it isn't built again every frame.
        const std::vector<Resolution>& Resolutions()
        {
            static std::vector<Resolution> list;
            static int listedFor = -1;
            const int modeInUse = FrontEndMenuManager.m_nPrefsVideoMode;
            if (list.empty() || listedFor != modeInUse)
            {
                list = ListResolutions(modeInUse);
                listedFor = modeInUse;
            }
            return list;
        }

        // Direct3D has restarted, possibly at another size. Glyph atlases are made for one screen size,
        // so the old ones are dropped; the right ones are built when text is next drawn.
        void OnDeviceRestarted()
        {
            fonts::ReleaseAtlases();
        }
    }

    void Install()
    {
        game_loop::BeforeExit("checking the list of resolutions", &ForgetDamagedList);
    }

    bool IsWindowSetByMod()
    {
        static const bool isLoaded = GetModuleHandleW(L"III.VC.SA.WindowedMode.asi") != nullptr;
        return isLoaded;
    }

    int ResolutionCount()
    {
        return static_cast<int>(Resolutions().size());
    }

    std::string ResolutionLabel(int index)
    {
        const std::vector<Resolution>& list = Resolutions();
        if (index < 0 || index >= static_cast<int>(list.size()))
        {
            return "?";
        }
        return std::format("{} × {}", list[index].width, list[index].height);
    }

    int PickedResolution()
    {
        const std::vector<Resolution>& list = Resolutions();
        const auto picked = std::ranges::find(list, FrontEndMenuManager.m_nDisplayVideoMode, &Resolution::mode);
        return picked == list.end() ? 0 : static_cast<int>(picked - list.begin());
    }

    void PickResolution(int index)
    {
        const std::vector<Resolution>& list = Resolutions();
        if (index >= 0 && index < static_cast<int>(list.size()))
        {
            FrontEndMenuManager.m_nDisplayVideoMode = list[index].mode;
        }
    }

    bool IsResolutionPending()
    {
        return FrontEndMenuManager.m_nDisplayVideoMode != FrontEndMenuManager.m_nPrefsVideoMode;
    }

    void ApplyResolution()
    {
        const int mode = FrontEndMenuManager.m_nDisplayVideoMode;
        Resolution wanted{};
        if (!ReadMode(mode, wanted))
        {
            log::Error("Resolution: there is no video mode {}", mode);
            CancelResolution();
            return;
        }

        log::Info("Resolution: changing to {}x{}x{} at {} Hz (mode {})", wanted.width, wanted.height, wanted.depth,
                  wanted.refreshRate, mode);
        // The same steps as in the stock menu (CMenuManager::ProcessPCMenuOptions).
        FrontEndMenuManager.m_nPrefsVideoMode = mode;
        plugin::Call<kSetVideoMode>(mode);
        CPostEffects::DoScreenModeDependentInitializations();
        OnDeviceRestarted();

        // SetVideoMode reports nothing, so compare the screen's size with the one asked for.
        const int width = static_cast<int>(SCREEN_WIDTH);
        const int height = static_cast<int>(SCREEN_HEIGHT);
        if (width == wanted.width && height == wanted.height)
        {
            log::Info("Resolution: now {}x{}", width, height);
        }
        else
        {
            log::Warning("Resolution: asked for {}x{}, but the screen is {}x{}", wanted.width, wanted.height, width,
                         height);
        }
    }

    void CancelResolution()
    {
        FrontEndMenuManager.m_nDisplayVideoMode = FrontEndMenuManager.m_nPrefsVideoMode;
    }

    int AntiAliasingCount()
    {
        return std::clamp(static_cast<int>(RwD3D9EngineGetMaxMultiSamplingLevels()), kAntiAliasingOff,
                          kMaxAntiAliasing);
    }

    int PickedAntiAliasing()
    {
        return std::clamp(FrontEndMenuManager.m_nPrefsAntiAliasingDisp - kAntiAliasingOff, 0, AntiAliasingCount() - 1);
    }

    void PickAntiAliasing(int index)
    {
        FrontEndMenuManager.m_nPrefsAntiAliasingDisp = index + kAntiAliasingOff;
    }

    bool IsAntiAliasingPending()
    {
        return FrontEndMenuManager.m_nPrefsAntiAliasingDisp != FrontEndMenuManager.m_nPrefsAntiAliasing;
    }

    void ApplyAntiAliasing()
    {
        const int level = FrontEndMenuManager.m_nPrefsAntiAliasingDisp;
        log::Info("Anti-aliasing: changing to level {} of {}", level - kAntiAliasingOff,
                  AntiAliasingCount() - kAntiAliasingOff);
        // The same steps as in the stock menu: the new level takes effect when the mode is set again.
        FrontEndMenuManager.m_nPrefsAntiAliasing = level;
        if (!RwD3D9ChangeMultiSamplingLevels(level))
        {
            log::Warning("Anti-aliasing: the graphics card refused level {}", level - kAntiAliasingOff);
        }
        plugin::Call<kSetVideoMode>(FrontEndMenuManager.m_nPrefsVideoMode);
        OnDeviceRestarted();
    }

    void CancelAntiAliasing()
    {
        FrontEndMenuManager.m_nPrefsAntiAliasingDisp = FrontEndMenuManager.m_nPrefsAntiAliasing;
    }
}
