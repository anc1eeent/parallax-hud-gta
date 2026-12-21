#include "games/sa/GameSettings.h"

#include <plugin.h>
#include <CAudioEngine.h>
#include <CCamera.h>
#include <CGamma.h>
#include <CMenuManager.h>
#include <CRenderer.h>
#include <CVehicle.h>
#include <Fx_c.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

#include "core/Log.h"

namespace parallax::sa::game_settings
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // Changes are saved once no new change has come for this long.
        constexpr auto kSaveDelay = std::chrono::seconds(1);

        // --- Sliders ----------------------------------------------------------------------------
        // The game stores the value itself, not a slider position, so any number of steps works.

        int ToStep(float value, float min, float max)
        {
            return std::clamp(static_cast<int>(std::lround((value - min) / (max - min) * kSliderSteps)), 0,
                              kSliderSteps);
        }

        float FromStep(int step, float min, float max)
        {
            return min + (max - min) * static_cast<float>(step) / kSliderSteps;
        }

        // Ranges of the stock sliders (CMenuManager::CheckSliderMovement, 0x573440).
        constexpr float kBrightnessMax = 384.0f;
        constexpr float kDrawDistanceMin = 0.925f;
        constexpr float kDrawDistanceMax = 1.8f;
        constexpr float kVolumeMax = 64.0f;
        constexpr float kMouseSensitivityMin = 1.0f / 3200.0f;
        constexpr float kMouseSensitivityMax = 1.0f / 200.0f;

        // The game's defaults (CMenuManager::SetDefaultPreferences, 0x573AE0).
        constexpr int kDefaultBrightness = 256;
        constexpr float kDefaultDrawDistance = 1.2f;
        constexpr char kDefaultVolume = 64;
        constexpr float kDefaultMouseSensitivity = 0.0025f;

        void SetBrightness(int value, bool instantly)
        {
            FrontEndMenuManager.m_nPrefsBrightness = value;
            // What CMenuManager::SetBrightness does: brightness is the screen's gamma.
            gamma.SetGamma(static_cast<float>(value) / 512.0f, instantly);
        }

        void SetDrawDistance(float value)
        {
            FrontEndMenuManager.m_fPrefsLOD = value;
            CRenderer::ms_lodDistScale = value;
        }

        void SetRadioVolume(char value)
        {
            FrontEndMenuManager.m_nPrefsMusicVolume = value;
            AudioEngine.SetMusicMasterVolume(value);
        }

        void SetEffectsVolume(char value)
        {
            FrontEndMenuManager.m_nPrefsSfxVolume = value;
            AudioEngine.SetEffectsMasterVolume(value);
        }

        bool MouseAndKeyboard()
        {
            return FrontEndMenuManager.m_nController == 0;
        }

        void SetControlScheme(int value)
        {
            FrontEndMenuManager.m_nController = static_cast<char>(value);
            // The camera follows the mouse only with mouse and keyboard.
            CCamera::m_bUseMouse3rdPerson = value == 0;
        }

        // --- Choices ----------------------------------------------------------------------------

        constexpr std::array<std::string_view, 2> kControlSchemes{"Mouse & Keyboard", "Gamepad"};
        constexpr std::array<std::string_view, 3> kRadarModes{"Map & Blips", "Blips Only", "Off"};
        constexpr std::array<std::string_view, 4> kFxQualities{"Low", "Medium", "High", "Very High"};
        // The order of the game's languages (eLanguage).
        constexpr std::array<std::string_view, 5> kLanguages{"English", "French", "German", "Italian", "Spanish"};

        // --- Controls ---------------------------------------------------------------------------

        constexpr std::array kControlsOptions{
            Option{
                .label = "Control Scheme",
                .description = "Play with mouse and keyboard, or with a gamepad. Mouse steering and flying "
                               "only work with mouse and keyboard.",
                .kind = Kind::Choice,
                .choices = kControlSchemes,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_nController); },
                .set = [](int value) { SetControlScheme(value); },
                .restore = [] { SetControlScheme(0); },
            },
            Option{
                .label = "Key Bindings",
                .description = "Choose which keys do what, on foot and in vehicles.",
                .kind = Kind::Link,
                .note = "Opens the game's own key binding page. Not available in this build yet.",
                .available = [] { return false; },
            },
        };

        constexpr std::array kControlsSections{
            Section{"CONTROLS", kControlsOptions},
        };

        // --- Mouse ------------------------------------------------------------------------------

        constexpr std::array kMouseLookOptions{
            Option{
                .label = "Sensitivity",
                .description = "How fast the camera turns when you move the mouse.",
                .kind = Kind::Slider,
                .get = [] { return ToStep(CCamera::m_fMouseAccelHorzntal, kMouseSensitivityMin, kMouseSensitivityMax); },
                .set = [](int step) {
                    CCamera::m_fMouseAccelHorzntal = FromStep(step, kMouseSensitivityMin, kMouseSensitivityMax);
                },
                .restore = [] { CCamera::m_fMouseAccelHorzntal = kDefaultMouseSensitivity; },
            },
            Option{
                .label = "Invert Vertical Look",
                .description = "Moving the mouse forward looks down instead of up.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(CMenuManager::bInvertMouseY); },
                .set = [](int value) { CMenuManager::bInvertMouseY = value != 0; },
                .restore = [] { CMenuManager::bInvertMouseY = false; },
            },
        };

        constexpr std::array kMouseVehicleOptions{
            Option{
                .label = "Steer With Mouse",
                .description = "Steer cars and bikes with the mouse instead of the keys.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(CVehicle::m_bEnableMouseSteering); },
                .set = [](int value) { CVehicle::m_bEnableMouseSteering = value != 0; },
                .restore = [] { CVehicle::m_bEnableMouseSteering = false; },
                .note = "Needs the Mouse & Keyboard control scheme.",
                .available = MouseAndKeyboard,
            },
            Option{
                .label = "Fly With Mouse",
                .description = "Fly planes and helicopters with the mouse.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(CVehicle::m_bEnableMouseFlying); },
                .set = [](int value) { CVehicle::m_bEnableMouseFlying = value != 0; },
                .restore = [] { CVehicle::m_bEnableMouseFlying = true; },
                .note = "Needs the Mouse & Keyboard control scheme.",
                .available = MouseAndKeyboard,
            },
        };

        constexpr std::array kMouseSections{
            Section{"LOOK", kMouseLookOptions},
            Section{"VEHICLES", kMouseVehicleOptions},
        };

        // --- Display ----------------------------------------------------------------------------

        constexpr std::array kScreenOptions{
            Option{
                .label = "Brightness",
                .description = "How bright the picture is.",
                .kind = Kind::Slider,
                .get = [] { return ToStep(static_cast<float>(FrontEndMenuManager.m_nPrefsBrightness), 0.0f, kBrightnessMax); },
                .set = [](int step) { SetBrightness(static_cast<int>(std::lround(FromStep(step, 0.0f, kBrightnessMax))), false); },
                .restore = [] { SetBrightness(kDefaultBrightness, true); },
                .note = "Changes the screen's gamma, which works in full-screen mode only.",
            },
            Option{
                .label = "Widescreen",
                .description = "The game's own widescreen mode.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsUseWideScreen); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsUseWideScreen = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsUseWideScreen = false; },
            },
        };

        constexpr std::array kHudOptions{
            Option{
                .label = "HUD",
                .description = "Show health, money, weapons and the radar while playing.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowHud); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowHud = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowHud = true; },
            },
            Option{
                .label = "Radar",
                .description = "What the radar shows: the map with blips, the blips only, or nothing.",
                .kind = Kind::Choice,
                .choices = kRadarModes,
                .get = [] { return FrontEndMenuManager.m_nPrefsRadarMode; },
                .set = [](int value) { FrontEndMenuManager.m_nPrefsRadarMode = value; },
                .restore = [] { FrontEndMenuManager.m_nPrefsRadarMode = 0; },
            },
            Option{
                .label = "Subtitles",
                .description = "Show what characters say as text.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowSubtitles); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowSubtitles = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowSubtitles = false; },
            },
            Option{
                .label = "Map Legend",
                .description = "Show the list of map icons next to the map in the pause menu.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowLegends); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowLegends = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowLegends = false; },
            },
        };

        constexpr std::array kGalleryOptions{
            Option{
                .label = "Store Gallery Photos",
                .description = "Keep the pictures taken with the in-game camera in the Gallery folder.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsSavePhotos); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsSavePhotos = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsSavePhotos = true; },
            },
        };

        constexpr std::array kDisplaySections{
            Section{"SCREEN", kScreenOptions},
            Section{"INTERFACE", kHudOptions},
            Section{"GALLERY", kGalleryOptions},
        };

        // --- Graphics ---------------------------------------------------------------------------

        constexpr std::array kQualityOptions{
            Option{
                .label = "Draw Distance",
                .description = "How far away buildings and objects stay detailed.",
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_fPrefsLOD, kDrawDistanceMin, kDrawDistanceMax); },
                .set = [](int step) { SetDrawDistance(FromStep(step, kDrawDistanceMin, kDrawDistanceMax)); },
                .restore = [] { SetDrawDistance(kDefaultDrawDistance); },
            },
            Option{
                .label = "Visual Effects",
                .description = "Detail of effects such as smoke, fire, sparks and water.",
                .kind = Kind::Choice,
                .choices = kFxQualities,
                .get = [] { return static_cast<int>(g_fx.GetFxQuality()); },
                .set = [](int value) { g_fx.SetFxQuality(static_cast<FxQuality_e>(value)); },
                .restore = [] { g_fx.SetFxQuality(FXQUALITY_HIGH); },
            },
            Option{
                .label = "Mip Mapping",
                .description = "Smooths textures in the distance.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsMipMapping); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsMipMapping = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsMipMapping = true; },
                .note = "Applies after restarting the game.",
            },
        };

        constexpr std::array kPerformanceOptions{
            Option{
                .label = "Frame Limiter",
                .description = "Caps the frame rate. Parts of the game were made for the cap and misbehave "
                               "without it.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsVsync); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsVsync = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsVsync = true; },
            },
        };

        constexpr std::array kGraphicsSections{
            Section{"QUALITY", kQualityOptions},
            Section{"PERFORMANCE", kPerformanceOptions},
        };

        // --- Audio ------------------------------------------------------------------------------

        constexpr std::array kVolumeOptions{
            Option{
                .label = "Radio",
                .description = "Volume of the radio.",
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_nPrefsMusicVolume, 0.0f, kVolumeMax); },
                .set = [](int step) { SetRadioVolume(static_cast<char>(std::lround(FromStep(step, 0.0f, kVolumeMax)))); },
                .restore = [] { SetRadioVolume(kDefaultVolume); },
            },
            Option{
                .label = "Sound Effects",
                .description = "Volume of everything else: sound effects and speech.",
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_nPrefsSfxVolume, 0.0f, kVolumeMax); },
                .set = [](int step) { SetEffectsVolume(static_cast<char>(std::lround(FromStep(step, 0.0f, kVolumeMax)))); },
                .restore = [] { SetEffectsVolume(kDefaultVolume); },
            },
        };

        constexpr std::array kRadioOptions{
            Option{
                .label = "Radio EQ",
                .description = "Boosts the bass of the radio.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsRadioEq); },
                .set = [](int value) {
                    FrontEndMenuManager.m_bPrefsRadioEq = value != 0;
                    AudioEngine.SetBassEnhanceOnOff(value != 0);
                },
                .restore = [] {
                    FrontEndMenuManager.m_bPrefsRadioEq = true;
                    AudioEngine.SetBassEnhanceOnOff(true);
                },
            },
            Option{
                .label = "Radio Auto-Tune",
                .description = "Getting into a vehicle tunes the radio to the station that suits it.",
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsRadioAutoSelect); },
                .set = [](int value) {
                    FrontEndMenuManager.m_bPrefsRadioAutoSelect = value != 0;
                    AudioEngine.SetRadioAutoRetuneOnOff(value != 0);
                },
                .restore = [] {
                    FrontEndMenuManager.m_bPrefsRadioAutoSelect = true;
                    AudioEngine.SetRadioAutoRetuneOnOff(true);
                },
            },
        };

        constexpr std::array kAudioSections{
            Section{"VOLUME", kVolumeOptions},
            Section{"RADIO", kRadioOptions},
        };

        // --- Language ---------------------------------------------------------------------------

        constexpr std::array kLanguageOptions{
            Option{
                .label = "Language",
                .description = "Language of the game's texts and subtitles. The mod's own screens stay in English.",
                .kind = Kind::Choice,
                .choices = kLanguages,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_nPrefsLanguage); },
                .set = [](int value) {
                    // What the stock Language page does: reload the texts in the new language.
                    FrontEndMenuManager.m_nPrefsLanguage = static_cast<char>(value);
                    FrontEndMenuManager.m_bReinitLanguageSettings = true;
                    FrontEndMenuManager.InitialiseChangedLanguageSettings(false);
                },
                // The game has no default language to go back to: Restore keeps it.
            },
        };

        constexpr std::array kLanguageSections{
            Section{"LANGUAGE", kLanguageOptions},
        };

        constexpr std::array kTabs{
            Tab{"CONTROLS", kControlsSections},
            Tab{"MOUSE", kMouseSections},
            Tab{"DISPLAY", kDisplaySections},
            Tab{"GRAPHICS", kGraphicsSections},
            Tab{"AUDIO", kAudioSections},
            Tab{"LANGUAGE", kLanguageSections},
        };

        // --- Saving -----------------------------------------------------------------------------

        struct SaveState
        {
            bool changed = false;
            Clock::time_point lastChange;
        };

        SaveState& Saving()
        {
            static SaveState state;
            return state;
        }

        void MarkChanged()
        {
            Saving().changed = true;
            Saving().lastChange = Clock::now();
        }

        void Save()
        {
            Saving().changed = false;
            FrontEndMenuManager.SaveSettings();
            log::Info("Settings saved");
        }
    }

    std::span<const Tab> Tabs()
    {
        return kTabs;
    }

    bool IsAvailable(const Option& option)
    {
        return !option.available || option.available();
    }

    int ValueCount(const Option& option)
    {
        switch (option.kind)
        {
        case Kind::Toggle:
            return 2;
        case Kind::Choice:
            return static_cast<int>(option.choices.size());
        case Kind::Slider:
            return kSliderSteps + 1;
        case Kind::Link:
            return 0;
        }
        return 0;
    }

    void Change(const Option& option, int value)
    {
        if (!IsAvailable(option) || !option.set || !option.get)
        {
            return;
        }
        if (option.kind == Kind::Slider)
        {
            value = std::clamp(value, 0, kSliderSteps);
        }
        else
        {
            const int count = ValueCount(option);
            if (count <= 0)
            {
                return;
            }
            value = ((value % count) + count) % count;
        }
        if (value == option.get())
        {
            return;
        }
        option.set(value);
        MarkChanged();
        log::Info("Settings: {} = {}", option.label, value);
    }

    void Restore(const Tab& tab)
    {
        for (const Section& section : tab.sections)
        {
            for (const Option& option : section.options)
            {
                if (option.restore)
                {
                    option.restore();
                }
            }
        }
        MarkChanged();
        log::Info("Settings: {} restored to defaults", tab.title);
    }

    void RestoreAll()
    {
        for (const Tab& tab : kTabs)
        {
            Restore(tab);
        }
    }

    void SaveWhenIdle()
    {
        if (Saving().changed && Clock::now() - Saving().lastChange >= kSaveDelay)
        {
            Save();
        }
    }

    void SaveIfChanged()
    {
        if (Saving().changed)
        {
            Save();
        }
    }
}
