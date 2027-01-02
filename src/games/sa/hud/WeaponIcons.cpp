#include "games/sa/hud/WeaponIcons.h"

#include <plugin.h>
#include <eWeaponType.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <system_error>
#include <utility>

#include "core/Module.h"
#include "core/render/Image.h"
#include "core/render/Pixels.h"
#include "games/sa/GameLoop.h"

namespace parallax::sa::weapon_icons
{
    namespace
    {
        using render::Image;
        using render::Pixels;
        using render::Rect;

        // As tools/art/weapon_icons.py makes them.
        constexpr float kFileScale = 3.0f; // pixels for one unit of the canvas
        constexpr float kMargin = 4.0f;    // around the weapon, in units

        constexpr int kCount = WEAPONTYPE_PARACHUTE + 1;

        struct Icon
        {
            bool tried = false;
            std::unique_ptr<Image> image; // null if the mod has no picture
        };

        struct State
        {
            float scale = 0.0f; // that the pictures are made for
            std::array<Icon, kCount> icons;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        // The gifts share one picture.
        int FileOf(int weapon)
        {
            return weapon >= WEAPONTYPE_DILDO1 && weapon <= WEAPONTYPE_VIBE2 ? WEAPONTYPE_DILDO1 : weapon;
        }

        // Scaled down once for this screen, so that every pixel of the picture is one of the screen.
        std::unique_ptr<Image> Make(int weapon, float scale)
        {
            const std::filesystem::path path = AssetDirectory() / "ui" / "hud" / "weapons" / std::format("{}.png", weapon);
            std::error_code error;
            if (!std::filesystem::exists(path, error))
            {
                return nullptr;
            }
            const std::optional<Pixels> file = Image::LoadPixels(path);
            if (!file)
            {
                return nullptr;
            }
            const float part = std::min(scale / kFileScale, 1.0f);
            Pixels made;
            made.width = std::max(static_cast<int>(std::lround(static_cast<float>(file->width) * part)), 1);
            made.height = std::max(static_cast<int>(std::lround(static_cast<float>(file->height) * part)), 1);
            made.rgba.resize(static_cast<std::size_t>(made.width) * made.height * 4);
            CopyScaled(*file, {0, 0, file->width, file->height}, made, {0, 0, made.width, made.height});
            return Image::FromPixels(std::format("weapon {}", weapon), std::move(made));
        }

        // Every picture is made when its weapon is first seen, and again only when the resolution changes.
        const Image* Find(int weapon, float scale)
        {
            State& state = Current();
            if (state.scale != scale)
            {
                state = {};
                state.scale = scale;
            }
            if (weapon < 0 || weapon >= kCount)
            {
                return nullptr;
            }
            const int file = FileOf(weapon);
            Icon& icon = state.icons[static_cast<std::size_t>(file)];
            if (!icon.tried)
            {
                icon.tried = true;
                icon.image = Make(file, scale);
            }
            return icon.image.get();
        }
    }

    void Install()
    {
        // The textures belong to RenderWare and must be freed before it shuts down.
        game_loop::BeforeExit("freeing the pictures of the weapons", [] { Current() = {}; });
    }

    std::optional<float> Draw(render::Painter& painter, float right, float top, int weapon, float opacity)
    {
        const float scale = painter.GetCanvas().Scale();
        const Image* image = Find(weapon, scale);
        if (!image)
        {
            return std::nullopt;
        }
        const float unit = 1.0f / std::min(scale, kFileScale);
        const float width = static_cast<float>(image->Width()) * unit;
        const float height = static_cast<float>(image->Height()) * unit;
        // On whole pixels of the screen, or the picture would get blurred.
        const auto whole = [scale](float place) { return std::round(place * scale) / scale; };
        painter.DrawImage(Rect::FromSize(whole(right + kMargin - width), whole(top - kMargin), width, height), *image,
                          render::colors::kWhite.Faded(opacity));
        return height - 2.0f * kMargin;
    }
}
