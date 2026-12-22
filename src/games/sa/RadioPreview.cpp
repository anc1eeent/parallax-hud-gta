#include "games/sa/RadioPreview.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CAEAudioHardware.h>
#include <CAERadioTrackManager.h>
#include <CAudioEngine.h>
#include <CMenuManager.h>
#include <eAudioEvents.h>
#include <eRadioID.h>

#include <chrono>
#include <cstdint>
#include <optional>

#include "core/Log.h"

namespace parallax::sa::radio_preview
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // CAERadioTrackManager::CheckForPause runs every frame while a station plays and turns the radio
        // off when the player is not in a vehicle.
        constexpr std::uintptr_t kCheckForPause = 0x4EA590;
        // CAEAudioHardware::SetChannelFrequencyScalingFactor(short channel, unsigned short slot, float factor)
        constexpr std::uintptr_t kSetChannelFrequency = 0x4D8960;
        // CAEUserRadioTrackManager::m_nUserTracksCount: how many of the player's own tracks the game found.
        constexpr std::uintptr_t kUserTracksCount = 0xB6B970 + 0x6;

        constexpr char kNormalBass = 0;

        // Static between two stations, as long as in the stock menu. Scrolling past several stations
        // doesn't start each of them.
        constexpr auto kTuningTime = std::chrono::milliseconds(700);
        // The game stops the static when the station starts. If it never does, the mod stops it.
        constexpr auto kLongestStatic = std::chrono::seconds(4);

        struct State
        {
            bool playing = false; // the Audio tab is open; the station itself may be "off"
            int station = RADIO_NONE;
            std::optional<Clock::time_point> startAt;
            std::optional<Clock::time_point> stopStaticAt;
        };

        // Function-local statics, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        SafetyHookInline& CheckForPauseHook()
        {
            static SafetyHookInline hook;
            return hook;
        }

        void __fastcall CheckForPause(CAERadioTrackManager* radio, void*)
        {
            if (!Current().playing)
            {
                CheckForPauseHook().thiscall<void>(radio);
                return;
            }
            // What the game does when the player is in a vehicle: play at normal speed (0 is paused).
            radio->m_bPausedLastFrame = false;
            plugin::CallMethod<kSetChannelFrequency, CAEAudioHardware*, short, unsigned short, float>(
                &AEAudioHardware, static_cast<short>(radio->m_nHardwareClientHandle), 0, 1.0f);
        }

        void PlaySound(eAudioEvents sound)
        {
            AudioEngine.ReportFrontendAudioEvent(sound, 0.0f, 1.0f);
        }

        // The station to play. As in the game, the user track station is silent without any tracks.
        int ChosenStation()
        {
            const int station = FrontEndMenuManager.m_nPrefsRadioStation;
            const bool hasUserTracks = *reinterpret_cast<const std::uint16_t*>(kUserTracksCount) > 0;
            if (station < RADIO_PLAYBACK_FM || station >= RADIO_NONE || (station == RADIO_USER_TRACKS && !hasUserTracks))
            {
                return RADIO_NONE;
            }
            return station;
        }
    }

    void Install()
    {
        CheckForPauseHook() = safetyhook::create_inline(reinterpret_cast<void*>(kCheckForPause),
                                                        reinterpret_cast<void*>(&CheckForPause));
        if (!CheckForPauseHook())
        {
            log::Warning("Couldn't hook CAERadioTrackManager::CheckForPause: no radio on the settings screen");
        }
    }

    void Play()
    {
        if (!CheckForPauseHook())
        {
            return;
        }

        State& state = Current();
        const Clock::time_point now = Clock::now();
        const int station = ChosenStation();

        if (!state.playing)
        {
            state = {.playing = true, .station = station};
            if (station != RADIO_NONE)
            {
                state.startAt = now;
            }
        }
        else if (station != state.station)
        {
            // The same sounds as in the stock menu: a click on or off, and static while tuning.
            AudioEngine.StopRadio(nullptr, true);
            state.startAt.reset();
            if (station == RADIO_NONE)
            {
                PlaySound(AE_FRONTEND_RADIO_CLICK_OFF);
                PlaySound(AE_FRONTEND_RADIO_RETUNE_STOP);
                state.stopStaticAt.reset();
            }
            else
            {
                if (state.station == RADIO_NONE)
                {
                    PlaySound(AE_FRONTEND_RADIO_CLICK_ON);
                }
                PlaySound(AE_FRONTEND_RADIO_RETUNE_START);
                state.startAt = now + kTuningTime;
                state.stopStaticAt = now + kLongestStatic;
            }
            state.station = station;
        }

        if (state.startAt && now >= *state.startAt)
        {
            state.startAt.reset();
            AudioEngine.StartRadio(state.station, kNormalBass);
            log::Info("Radio preview: station {}", state.station);
        }
        if (state.stopStaticAt && now >= *state.stopStaticAt)
        {
            state.stopStaticAt.reset();
            PlaySound(AE_FRONTEND_RADIO_RETUNE_STOP);
        }
    }

    void Stop()
    {
        if (!Current().playing)
        {
            return;
        }
        Current() = {};
        AudioEngine.StopRadio(nullptr, true);
        PlaySound(AE_FRONTEND_RADIO_RETUNE_STOP);
    }
}
