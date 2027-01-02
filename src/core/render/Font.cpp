#include "core/render/Font.h"

#include <RenderWare.h>

// stb_truetype packs atlases with stb_rect_pack when it is included first.
#include <stb/stb_rect_pack.h>
#include <stb/stb_truetype.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>

#include "core/Log.h"
#include "core/Module.h"

namespace parallax::render
{
    namespace
    {
        struct CodepointRange
        {
            char32_t first;
            int count;
        };

        // The characters baked into every atlas, as far as the font has them: printable ASCII, Latin-1,
        // Turkish, the typographic marks UI text uses, the arrows shown on key prompts, and Cyrillic for translated
        // games. tools/fonts/cyrillic_fonts.py has the same list without the Turkish letters.
        constexpr std::array kRanges{
            CodepointRange{0x0020, 0x7F - 0x20}, // ASCII
            CodepointRange{0x00A0, 0x100 - 0xA0}, // Latin-1 Supplement
            CodepointRange{0x011E, 2},            // Turkish g with a breve
            CodepointRange{0x0130, 2},            // Turkish I with a dot, i without one
            CodepointRange{0x015E, 2},            // Turkish s with a cedilla
            CodepointRange{0x0400, 0x460 - 0x400}, // Cyrillic
            CodepointRange{0x0490, 2},            // Ukrainian ghe with upturn
            CodepointRange{0x2013, 2},            // en and em dash
            CodepointRange{0x2018, 2},            // single quotes
            CodepointRange{0x201C, 2},            // double quotes
            CodepointRange{0x2022, 1},            // bullet
            CodepointRange{0x2026, 1},            // ellipsis
            CodepointRange{0x2190, 4},            // arrows: left, up, right, down
        };

        constexpr int CountGlyphs()
        {
            int count = 0;
            for (const CodepointRange& range : kRanges)
            {
                count += range.count;
            }
            return count;
        }

        constexpr int kGlyphCount = CountGlyphs();

        // Small text is rasterized at twice the horizontal resolution, so letters can sit between whole
        // pixels and spacing stays even. Large text doesn't need it: half a pixel of spacing is invisible
        // there, and the atlas would be twice as big. One pixel of padding keeps neighbours from bleeding in.
        constexpr float kOversampleBelowPixels = 48.0f;
        constexpr int kPadding = 1;

        // Atlases are built for pixel sizes rounded to a quarter pixel, so tiny differences in scale
        // share an atlas instead of each building a new one.
        constexpr float kSizeStep = 0.25f;

        // More sizes than this at once means something is animating the size; start over.
        constexpr std::size_t kMaxAtlases = 16;

        // How long to wait before trying again to create a texture that failed.
        using Clock = std::chrono::steady_clock;
        constexpr auto kRetryDelay = std::chrono::seconds(1);

        // Index of a character's slot in an atlas, or -1 if no atlas contains it.
        int SlotOf(char32_t codepoint)
        {
            int offset = 0;
            for (const CodepointRange& range : kRanges)
            {
                if (codepoint >= range.first && codepoint < range.first + range.count)
                {
                    return offset + static_cast<int>(codepoint - range.first);
                }
                offset += range.count;
            }
            return -1;
        }

        // Reads one character from UTF-8 text and moves `i` past it. Malformed bytes read as U+FFFD,
        // which no atlas contains, so they draw as '?'.
        char32_t NextCodepoint(std::string_view text, std::size_t& i)
        {
            const auto byte = [&](std::size_t at) { return static_cast<unsigned char>(text[at]); };
            const unsigned char lead = byte(i);
            int length = 1;
            char32_t codepoint = lead;
            if (lead >= 0xF0)
            {
                length = 4;
                codepoint = lead & 0x07;
            }
            else if (lead >= 0xE0)
            {
                length = 3;
                codepoint = lead & 0x0F;
            }
            else if (lead >= 0xC0)
            {
                length = 2;
                codepoint = lead & 0x1F;
            }
            else if (lead >= 0x80)
            {
                ++i;
                return 0xFFFD;
            }

            if (i + length > text.size())
            {
                i = text.size();
                return 0xFFFD;
            }
            for (int k = 1; k < length; ++k)
            {
                const unsigned char next = byte(i + k);
                if ((next & 0xC0) != 0x80)
                {
                    i += k;
                    return 0xFFFD;
                }
                codepoint = (codepoint << 6) | (next & 0x3F);
            }
            i += length;
            return codepoint;
        }
    }

    // A texture holding every character of kRanges at one pixel size.
    struct Font::Atlas
    {
        float pixelSize = 0.0f;
        int width = 0;
        int height = 0;
        RwRaster* raster = nullptr;
        std::array<stbtt_packedchar, kGlyphCount> glyphs{};

        Atlas() = default;
        Atlas(const Atlas&) = delete;
        Atlas& operator=(const Atlas&) = delete;

        ~Atlas()
        {
            if (raster && !ProgramEnds())
            {
                RwRasterDestroy(raster);
            }
        }
    };

    struct Font::Impl
    {
        std::string name;
        std::vector<unsigned char> data;
        stbtt_fontinfo info{};

        // Font units per em are converted with this: size in pixels * emScale = pixels per font unit.
        float emScale = 0.0f;
        float capHeight = 0.0f; // in font units
        float ascent = 0.0f;
        float descent = 0.0f;

        // Per atlas slot: the font's glyph index (0 if the font lacks the character) and its advance.
        std::array<int, kGlyphCount> glyphIndex{};
        std::array<int, kGlyphCount> advance{};
        int fallbackSlot = 0;

        const Font* standIn = nullptr;

        // Both keyed by pixel size in kSizeStep units: the atlases, and for sizes that failed to build,
        // when to try again.
        std::map<int, std::unique_ptr<Atlas>> atlases;
        std::map<int, Clock::time_point> retryAt;

        bool Has(char32_t codepoint) const
        {
            const int slot = SlotOf(codepoint);
            return slot >= 0 && glyphIndex[slot] != 0;
        }

        // The slot to draw for a character: its own, or '?' when the font or the atlas lacks it.
        int DrawableSlot(char32_t codepoint) const
        {
            return Has(codepoint) ? SlotOf(codepoint) : fallbackSlot;
        }
    };

    Font::Font() = default;
    Font::~Font() = default;

    std::unique_ptr<Font> Font::Load(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            log::Error("Font file not found: {}", log::ToUtf8(path));
            return nullptr;
        }

        auto impl = std::make_unique<Impl>();
        impl->name = log::ToUtf8(path.stem());
        impl->data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());

        // stb_truetype keeps a pointer into `data`, which stays put from here on.
        const int offset = stbtt_GetFontOffsetForIndex(impl->data.data(), 0);
        if (offset < 0 || !stbtt_InitFont(&impl->info, impl->data.data(), offset))
        {
            log::Error("Not a TrueType font: {}", log::ToUtf8(path));
            return nullptr;
        }

        impl->emScale = stbtt_ScaleForMappingEmToPixels(&impl->info, 1.0f);

        int ascent = 0;
        int descent = 0;
        int lineGap = 0;
        stbtt_GetFontVMetrics(&impl->info, &ascent, &descent, &lineGap);
        impl->ascent = static_cast<float>(ascent);
        impl->descent = static_cast<float>(-descent);

        // Cap height is the top of the 'H'; most fonts also store it in their OS/2 table, but
        // measuring the letter works for every font.
        int x0 = 0;
        int y0 = 0;
        int x1 = 0;
        int y1 = 0;
        impl->capHeight = stbtt_GetCodepointBox(&impl->info, 'H', &x0, &y0, &x1, &y1)
                              ? static_cast<float>(y1)
                              : impl->ascent * 0.7f;

        int slot = 0;
        for (const CodepointRange& range : kRanges)
        {
            for (int k = 0; k < range.count; ++k, ++slot)
            {
                const int glyph = stbtt_FindGlyphIndex(&impl->info, static_cast<int>(range.first) + k);
                int leftSideBearing = 0;
                impl->glyphIndex[slot] = glyph;
                stbtt_GetGlyphHMetrics(&impl->info, glyph, &impl->advance[slot], &leftSideBearing);
            }
        }
        impl->fallbackSlot = SlotOf(U'?');

        log::Info("Loaded font {}", impl->name);

        std::unique_ptr<Font> font(new Font());
        font->impl_ = std::move(impl);
        return font;
    }

    const std::string& Font::Name() const
    {
        return impl_->name;
    }

    void Font::SetStandIn(const Font* font)
    {
        impl_->standIn = font;
    }

    const Font* Font::StandInFor(std::string_view text) const
    {
        // Whole lines, not single letters: two fonts in one word would show.
        for (std::size_t i = 0; impl_->standIn && i < text.size();)
        {
            const char32_t codepoint = NextCodepoint(text, i);
            if (!impl_->Has(codepoint) && impl_->standIn->impl_->Has(codepoint))
            {
                return impl_->standIn;
            }
        }
        return nullptr;
    }

    float Font::StandInScale() const
    {
        return CapHeight(1.0f) / impl_->standIn->CapHeight(1.0f);
    }

    float Font::CapHeight(float size) const
    {
        return impl_->capHeight * impl_->emScale * size;
    }

    float Font::Ascent(float size) const
    {
        return impl_->ascent * impl_->emScale * size;
    }

    float Font::Descent(float size) const
    {
        return impl_->descent * impl_->emScale * size;
    }

    float Font::MeasureWidth(std::string_view text, float size, float tracking) const
    {
        if (const Font* standIn = StandInFor(text))
        {
            // The tracking is a fraction of the size, and stays as wide as in this font.
            const float larger = StandInScale();
            return standIn->MeasureWidth(text, size * larger, tracking / larger);
        }

        const float scale = impl_->emScale * size;
        float width = 0.0f;
        int previousGlyph = -1;
        int count = 0;

        for (std::size_t i = 0; i < text.size();)
        {
            const int slot = impl_->DrawableSlot(NextCodepoint(text, i));
            const int glyph = impl_->glyphIndex[slot];
            if (previousGlyph >= 0)
            {
                width += stbtt_GetGlyphKernAdvance(&impl_->info, previousGlyph, glyph) * scale;
            }
            width += impl_->advance[slot] * scale;
            previousGlyph = glyph;
            ++count;
        }

        // Tracking goes between letters, not after the last one, so right-aligned text ends exactly
        // where it should.
        if (count > 1)
        {
            width += tracking * size * static_cast<float>(count - 1);
        }
        return width;
    }

    void Font::ReleaseAtlases() const
    {
        impl_->atlases.clear();
        impl_->retryAt.clear();
    }

    const Font::Atlas* Font::GetAtlas(float pixelSize) const
    {
        const int key = std::max(1, static_cast<int>(std::lround(pixelSize / kSizeStep)));
        if (const auto found = impl_->atlases.find(key); found != impl_->atlases.end())
        {
            return found->second.get();
        }
        const auto failed = impl_->retryAt.find(key);
        if (failed != impl_->retryAt.end() && Clock::now() < failed->second)
        {
            return nullptr;
        }
        if (impl_->atlases.size() >= kMaxAtlases)
        {
            impl_->atlases.clear();
        }

        auto atlas = std::make_unique<Atlas>();
        atlas->pixelSize = static_cast<float>(key) * kSizeStep;

        std::array<stbtt_pack_range, kRanges.size()> ranges{};
        int offset = 0;
        for (std::size_t r = 0; r < kRanges.size(); ++r)
        {
            ranges[r].font_size = STBTT_POINT_SIZE(atlas->pixelSize); // size of the em, as design tools use
            ranges[r].first_unicode_codepoint_in_range = static_cast<int>(kRanges[r].first);
            ranges[r].num_chars = kRanges[r].count;
            ranges[r].chardata_for_range = atlas->glyphs.data() + offset;
            offset += kRanges[r].count;
        }

        // Try power-of-two sizes from small to large until every glyph fits.
        constexpr std::array<std::array<int, 2>, 7> kSizes{
            {{256, 256}, {512, 256}, {512, 512}, {1024, 512}, {1024, 1024}, {2048, 1024}, {2048, 2048}}};
        std::vector<unsigned char> coverage;
        bool packed = false;
        for (const auto& [width, height] : kSizes)
        {
            coverage.assign(static_cast<std::size_t>(width) * height, 0);
            stbtt_pack_context context{};
            if (!stbtt_PackBegin(&context, coverage.data(), width, height, 0, kPadding, nullptr))
            {
                break;
            }
            stbtt_PackSetOversampling(&context, atlas->pixelSize < kOversampleBelowPixels ? 2 : 1, 1);
            packed = stbtt_PackFontRanges(&context, impl_->data.data(), 0, ranges.data(),
                                          static_cast<int>(ranges.size())) != 0;
            stbtt_PackEnd(&context);
            if (packed)
            {
                atlas->width = width;
                atlas->height = height;
                break;
            }
        }

        bool textureReady = false;
        if (packed)
        {
            // White letters whose alpha is the glyph coverage; the vertex color tints them.
            constexpr RwInt32 kFlags = static_cast<RwInt32>(rwRASTERTYPETEXTURE) | static_cast<RwInt32>(rwRASTERFORMAT8888);
            atlas->raster = RwRasterCreate(atlas->width, atlas->height, 32, kFlags);
            RwUInt8* pixels = atlas->raster ? RwRasterLock(atlas->raster, 0, rwRASTERLOCKWRITE) : nullptr;
            if (pixels)
            {
                const int stride = RwRasterGetStride(atlas->raster);
                for (int y = 0; y < atlas->height; ++y)
                {
                    RwUInt8* row = pixels + static_cast<std::ptrdiff_t>(y) * stride;
                    const unsigned char* source = coverage.data() + static_cast<std::ptrdiff_t>(y) * atlas->width;
                    for (int x = 0; x < atlas->width; ++x)
                    {
                        // Direct3D 9 stores 8888 pixels as blue, green, red, alpha.
                        row[x * 4 + 0] = 255;
                        row[x * 4 + 1] = 255;
                        row[x * 4 + 2] = 255;
                        row[x * 4 + 3] = source[x];
                    }
                }
                RwRasterUnlock(atlas->raster);
                textureReady = true;
            }
        }

        if (!textureReady)
        {
            // Creating the texture can fail for a moment, while Direct3D restarts for example, so it is
            // tried again later, but not every frame. Glyphs that don't fit never will.
            if (failed == impl_->retryAt.end())
            {
                log::Error("Font {}: could not build an atlas for {:.2f} px ({})", impl_->name, atlas->pixelSize,
                           packed ? "no texture, will retry" : "the glyphs don't fit");
            }
            impl_->retryAt[key] = packed ? Clock::now() + kRetryDelay : Clock::time_point::max();
            return nullptr;
        }

        log::Info("Font {}: {}x{} atlas for {:.2f} px", impl_->name, atlas->width, atlas->height, atlas->pixelSize);
        impl_->retryAt.erase(key);
        return impl_->atlases.emplace(key, std::move(atlas)).first->second.get();
    }

    RwRaster* Font::Layout(std::string_view text, float pixelSize, float trackingPixels, Vec2 pen,
                           std::vector<GlyphQuad>& quads) const
    {
        if (const Font* standIn = StandInFor(text))
        {
            return standIn->Layout(text, pixelSize * StandInScale(), trackingPixels, pen, quads);
        }

        quads.clear();
        const Atlas* atlas = GetAtlas(pixelSize);
        if (!atlas)
        {
            return nullptr;
        }

        // The atlas may be up to an eighth of a pixel off the requested size; stretch its glyphs by
        // that tiny ratio so spacing matches MeasureWidth exactly.
        const float stretch = pixelSize / atlas->pixelSize;
        const float scale = impl_->emScale * pixelSize;
        const float uScale = 1.0f / static_cast<float>(atlas->width);
        const float vScale = 1.0f / static_cast<float>(atlas->height);

        int previousGlyph = -1;
        for (std::size_t i = 0; i < text.size();)
        {
            const int slot = impl_->DrawableSlot(NextCodepoint(text, i));
            const int glyph = impl_->glyphIndex[slot];
            if (previousGlyph >= 0)
            {
                pen.x += stbtt_GetGlyphKernAdvance(&impl_->info, previousGlyph, glyph) * scale + trackingPixels;
            }

            const stbtt_packedchar& packed = atlas->glyphs[slot];
            if (packed.x1 > packed.x0 && packed.y1 > packed.y0) // spaces have no pixels
            {
                quads.push_back({
                    {pen.x + packed.xoff * stretch, pen.y + packed.yoff * stretch, pen.x + packed.xoff2 * stretch,
                     pen.y + packed.yoff2 * stretch},
                    {packed.x0 * uScale, packed.y0 * vScale, packed.x1 * uScale, packed.y1 * vScale},
                });
            }

            pen.x += impl_->advance[slot] * scale;
            previousGlyph = glyph;
        }
        return atlas->raster;
    }
}
