#include "games/sa/Fonts.h"

#include <plugin.h>

#include <array>
#include <memory>

#include "core/Module.h"

namespace parallax::sa::fonts
{
    namespace
    {
        enum Slot
        {
            kText,
            kTextMedium,
            kTextBold,
            kHeading,
            kHeadingBold,
            kSlotCount,
        };

        // Paths below <ASI folder>/ParallaxHUD/fonts, in Slot order.
        constexpr std::array<const char*, kSlotCount> kFiles{
            "RethinkSans/RethinkSans-Regular.ttf",
            "RethinkSans/RethinkSans-Medium.ttf",
            "RethinkSans/RethinkSans-Bold.ttf",
            "SairaExtraCondensed/SairaExtraCondensed-SemiBold.ttf",
            "SairaExtraCondensed/SairaExtraCondensed-Bold.ttf",
        };

        // A function-local static, so it is constructed on first use rather than at an unspecified
        // point among the other globals.
        std::array<std::unique_ptr<render::Font>, kSlotCount>& Loaded()
        {
            static std::array<std::unique_ptr<render::Font>, kSlotCount> fonts;
            return fonts;
        }

        const render::Font* Get(Slot slot)
        {
            return Loaded()[slot].get();
        }
    }

    void Install()
    {
        const std::filesystem::path folder = AssetDirectory() / "fonts";
        for (int slot = 0; slot < kSlotCount; ++slot)
        {
            Loaded()[slot] = render::Font::Load(folder / kFiles[slot]);
        }

        // Atlas textures belong to RenderWare and must be freed before it shuts down; the fonts
        // themselves live until the mod is unloaded.
        plugin::Events::shutdownRwEvent += [] { ReleaseAtlases(); };
    }

    void ReleaseAtlases()
    {
        for (const auto& font : Loaded())
        {
            if (font)
            {
                font->ReleaseAtlases();
            }
        }
    }

    const render::Font* Text()
    {
        return Get(kText);
    }

    const render::Font* TextMedium()
    {
        return Get(kTextMedium);
    }

    const render::Font* TextBold()
    {
        return Get(kTextBold);
    }

    const render::Font* Heading()
    {
        return Get(kHeading);
    }

    const render::Font* HeadingBold()
    {
        return Get(kHeadingBold);
    }
}
