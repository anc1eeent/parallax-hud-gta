#include "games/sa/SavePictures.h"

#include <plugin.h>
#include <CStreaming.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/Guard.h"
#include "core/Log.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Image.h"
#include "core/render/Pixels.h"
#include "games/sa/FrameCapture.h"
#include "games/sa/GameLoop.h"
#include "games/sa/GameStart.h"
#include "games/sa/Panorama.h"
#include "games/sa/SaveInfo.h"
#include "games/sa/Scenes.h"

namespace parallax::sa::save_pictures
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr int kSlotCount = game_start::kAutosaveSlot; // the last one
        constexpr int kPictureHeight = 540;

        // Moving the panorama stops the game for a moment, so it waits until the selection rests on a save.
        constexpr float kRestMs = 250.0f;
        // Buildings fade in after a move. The picture is taken once the game has loaded what it asked for, but
        // not before the first time and not later than the second.
        constexpr float kMinSettleMs = 1200.0f;
        constexpr float kMaxSettleMs = 4000.0f;
        constexpr float kFadeInMs = 250.0f;

        struct Picture
        {
            bool tried = false; // taken, or known to be impossible
            std::unique_ptr<render::Image> image;
            std::optional<save::Date> date; // of the save it belongs to: the slot may be saved over
            Clock::time_point readyAt;
        };

        struct State
        {
            std::array<Picture, kSlotCount> pictures;
            std::vector<std::string> usedScenes; // so that saves from one town don't all look the same

            int selected = 0; // the save slot the selection rests on
            Clock::time_point selectedAt;
            int moving = 0; // the save slot the panorama has moved for; 0 when there is none
            Clock::time_point movedAt;
            std::optional<int> panorama; // the save that it moved for last
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        float MillisecondsSince(Clock::time_point time)
        {
            return std::chrono::duration<float, std::milli>(Clock::now() - time).count();
        }

        Picture& PictureOf(int slot)
        {
            return Current().pictures[static_cast<std::size_t>(slot - 1)];
        }

        // Runs when the world is drawn and the mod's screen isn't yet, so the frame shows only the world.
        void TakePicture()
        {
            State& state = Current();
            if (state.moving == 0)
            {
                return;
            }
            const float settled = MillisecondsSince(state.movedAt);
            if (settled < kMinSettleMs || (CStreaming::ms_numModelsRequested > 0 && settled < kMaxSettleMs))
            {
                return;
            }

            Picture& picture = PictureOf(state.moving);
            picture.tried = true;
            picture.readyAt = Clock::now();
            if (std::optional<render::Pixels> frame = CaptureFrame(kPictureHeight))
            {
                picture.image = render::Image::FromPixels("save picture", std::move(*frame));
                log::Info("Picture for save {}: taken {:.0f} ms after the move", state.moving, settled);
            }
            state.moving = 0;
        }

        void ReleaseTextures()
        {
            for (const Picture& picture : Current().pictures)
            {
                if (picture.image)
                {
                    picture.image->ReleaseTexture();
                }
            }
        }

        // Forgets the slot's picture when it belongs to an older save.
        void DropOutdated(const startup::SaveSlot& save)
        {
            Picture& picture = PictureOf(save.slot);
            const std::optional<save::Date> date = save.info ? save.info->date : std::nullopt;
            if (picture.date != date)
            {
                picture = {};
                picture.date = date;
            }
        }
    }

    void Install()
    {
        // After the world and its post effects, before the HUD.
        plugin::Events::renderEffectsEvent += [] { Guarded("taking a picture for a save", &TakePicture); };
        // Leaves the memory of the graphics card to the game; the textures come back when they are needed.
        plugin::Events::reInitGameEvent.before += []
        {
            Cancel();
            ReleaseTextures();
        };
        // The textures belong to RenderWare and must be freed before it shuts down.
        game_loop::BeforeExit("freeing the pictures of the saves", [] { ReleaseTextures(); });
    }

    void Update(const startup::SaveSlot& save)
    {
        DropOutdated(save);
        if (!panorama::IsActive())
        {
            return; // without a world there is nothing to take a picture of
        }
        State& state = Current();
        if (state.selected != save.slot)
        {
            state.selected = save.slot;
            state.selectedAt = Clock::now();
        }
        Picture& picture = PictureOf(save.slot);
        if (picture.tried || state.moving != 0 || MillisecondsSince(state.selectedAt) < kRestMs)
        {
            return;
        }

        const std::optional<scenes::Setup> setup =
            save.info ? scenes::ForSave(*save.info, state.usedScenes) : std::nullopt;
        if (!setup)
        {
            picture.tried = true;
            return;
        }
        state.usedScenes.push_back(setup->scene.id);
        panorama::Show(*setup);
        state.moving = save.slot;
        state.movedAt = Clock::now();
        state.panorama = save.slot;
    }

    std::optional<int> PanoramaSlot()
    {
        return Current().panorama;
    }

    bool Has(const startup::SaveSlot& save)
    {
        DropOutdated(save);
        return save.info && PictureOf(save.slot).image;
    }

    void Cancel()
    {
        Current().moving = 0;
    }

    float Draw(render::Painter& painter, render::Vec2 topLeft, float width, const startup::SaveSlot& save, float opacity)
    {
        DropOutdated(save);
        const Picture& picture = PictureOf(save.slot);
        // On the start screen a picture that wasn't tried yet will come; in the pause menu it won't.
        if (!save.info || (!picture.image && (picture.tried || !panorama::IsActive())))
        {
            return 0.0f;
        }
        const render::Canvas& canvas = painter.GetCanvas();
        const float height = width * canvas.Height() / canvas.Width();
        const render::Rect rect = render::Rect::FromSize(topLeft.x, topLeft.y, width, height);
        painter.FillRect(rect, render::colors::kBlack.WithAlpha(70).Faded(opacity));
        if (picture.image)
        {
            const float shown = std::min(1.0f, MillisecondsSince(picture.readyAt) / kFadeInMs);
            painter.DrawImage(rect, *picture.image, render::colors::kWhite.Faded(opacity * shown));
        }
        return height;
    }
}
