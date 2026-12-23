#include "games/sa/ScreenBackground.h"

#include <plugin.h>

#include <cstdint>
#include <memory>

#include "core/Module.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Image.h"

namespace parallax::sa::screen_background
{
    namespace
    {
        using render::Color;

        // Two greens of the Definitive Edition menus, deepened so white text stays readable.
        constexpr Color kGreenDark = Color::FromHex(0x2F4A2E);
        constexpr Color kGreenLight = Color::FromHex(0x95B186);

        // A function-local static, constructed on first use (see Log.cpp for why).
        std::unique_ptr<render::Image>& Silhouettes()
        {
            static std::unique_ptr<render::Image> image;
            return image;
        }

        Color Mix(Color a, Color b, float t)
        {
            const auto channel = [t](std::uint8_t from, std::uint8_t to)
            { return static_cast<std::uint8_t>(from + (to - from) * t + 0.5f); };
            return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a)};
        }
    }

    void Install()
    {
        Silhouettes() = render::Image::Load(AssetDirectory() / "ui" / "settings-silhouettes.png");

        // The texture belongs to RenderWare and must be freed before it shuts down.
        plugin::Events::shutdownRwEvent += []
        {
            if (Silhouettes())
            {
                Silhouettes()->ReleaseTexture();
            }
        };
    }

    void Draw(render::Painter& painter, float opacity, float silhouettes)
    {
        const render::Canvas& canvas = painter.GetCanvas();
        // Light at the top right, dark at the bottom left. The gradient is linear across the
        // screen, so the four corners describe it exactly.
        const auto at = [opacity](float t) { return Mix(kGreenDark, kGreenLight, t).Faded(opacity); };
        painter.FillRect({0.0f, 0.0f, canvas.Width(), canvas.Height()}, at(0.4f), at(1.0f), at(0.6f), at(0.0f));

        // The silhouettes sit in the bottom-right corner at their own size, whatever the screen's shape.
        if (const render::Image* image = Silhouettes().get())
        {
            const float width = static_cast<float>(image->Width());
            const float height = static_cast<float>(image->Height());
            painter.DrawImage({canvas.Width() - width, canvas.Height() - height, canvas.Width(), canvas.Height()},
                              *image, render::colors::kWhite.Faded(opacity * silhouettes));
        }
    }
}
