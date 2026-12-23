#include "games/sa/Icons.h"

#include <plugin.h>

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "core/Module.h"
#include "core/render/Image.h"

namespace parallax::sa::icons
{
    namespace
    {
        // File names, in the order of Icon. Each icon has an outlined version and a "-filled" one.
        constexpr std::array kNames{"map", "game", "brief", "stats", "settings", "quit"};

        struct Pictures
        {
            std::unique_ptr<render::Image> outlined;
            std::unique_ptr<render::Image> filled;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        std::array<Pictures, kNames.size()>& All()
        {
            static std::array<Pictures, kNames.size()> pictures;
            return pictures;
        }
    }

    void Install()
    {
        const auto folder = AssetDirectory() / "ui" / "icons";
        for (std::size_t i = 0; i < kNames.size(); ++i)
        {
            const std::string name = kNames[i];
            All()[i].outlined = render::Image::Load(folder / (name + ".png"));
            All()[i].filled = render::Image::Load(folder / (name + "-filled.png"));
        }

        // The textures belong to RenderWare and must be freed before it shuts down.
        plugin::Events::shutdownRwEvent += []
        {
            for (const Pictures& pictures : All())
            {
                for (const render::Image* image : {pictures.outlined.get(), pictures.filled.get()})
                {
                    if (image)
                    {
                        image->ReleaseTexture();
                    }
                }
            }
        };
    }

    void Draw(render::Painter& painter, const render::Rect& rect, Icon icon, bool filled, render::Color color)
    {
        const Pictures& pictures = All()[static_cast<std::size_t>(icon)];
        if (const render::Image* image = filled ? pictures.filled.get() : pictures.outlined.get())
        {
            painter.DrawImage(rect, *image, color);
        }
    }
}
