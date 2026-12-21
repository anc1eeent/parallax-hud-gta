// TrueType fonts for UI text, drawn with Painter::DrawString.
//
// A Font holds the font file in memory. The first time text is drawn at a given pixel size, every
// character the UI needs is rasterized once into a texture, the glyph atlas; after that each letter
// is a small textured rectangle. Atlases are built for the exact pixel size on screen, so text stays
// sharp at every resolution. Spacing uses the font's own kerning, plus optional tracking.
//
// Uses stb_truetype (third_party/stb). Text is UTF-8; characters outside the atlas draw as '?'.

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/render/Color.h"
#include "core/render/Geometry.h"

struct RwRaster;

namespace parallax::render
{
    class Font;

    enum class TextAlign
    {
        Left,
        Center,
        Right,
    };

    // How a piece of text looks. Sizes are in virtual canvas units, like every other size.
    struct TextStyle
    {
        const Font* font = nullptr;

        // Font size, the same value a design tool such as Figma shows.
        float size = 32.0f;

        Color color = colors::kWhite;

        // Extra space between letters, as a fraction of the font size: 0.05 adds 5%. Figma's
        // "letter spacing" in percent divided by 100.
        float tracking = 0.0f;
    };

    class Font
    {
    public:
        // Loads a .ttf file. Returns nullptr, and writes the reason to the log, if the file is
        // missing or is not a font.
        static std::unique_ptr<Font> Load(const std::filesystem::path& path);

        ~Font();
        Font(const Font&) = delete;
        Font& operator=(const Font&) = delete;

        // The file name without extension, for the log.
        const std::string& Name() const;

        // Height of capital letters above the baseline at the given font size.
        float CapHeight(float size) const;

        // How far the tallest letters reach above the baseline, and the lowest ones below it
        // (a positive number), at the given font size.
        float Ascent(float size) const;
        float Descent(float size) const;

        // Width of a line of text at the given font size, with kerning and tracking.
        float MeasureWidth(std::string_view text, float size, float tracking) const;

        // Frees the glyph atlases. Call before RenderWare shuts down; atlases are rebuilt on next use.
        void ReleaseAtlases() const;

        // One letter ready to draw: where it goes on screen and which part of the atlas it shows.
        // Produced for the Painter.
        struct GlyphQuad
        {
            Rect pixels;
            Rect uv;
        };

    private:
        friend class Painter;

        // Lays out a line of text in screen pixels, starting at `pen` (left edge, baseline). Fills
        // `quads` and returns the atlas texture they sample from, or nullptr if there is nothing to draw.
        RwRaster* Layout(std::string_view text, float pixelSize, float trackingPixels, Vec2 pen,
                         std::vector<GlyphQuad>& quads) const;

        struct Atlas;
        struct Impl;

        Font();
        const Atlas* GetAtlas(float pixelSize) const;

        std::unique_ptr<Impl> impl_;
    };
}
