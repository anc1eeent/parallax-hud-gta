// A picture drawn with Painter::DrawImage, loaded from a PNG file or made in memory.
//
// The pixels stay in memory; the texture is created the first time the image is drawn and can be
// freed and rebuilt at any time, the same way glyph atlases are (see Font.h).
//
// Uses stb_image (third_party/stb).

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "core/render/Geometry.h"
#include "core/render/Pixels.h"

struct RwRaster;

namespace parallax::render
{
    class Image
    {
    public:
        // Loads a PNG file. Returns nullptr, and writes the reason to the log, if the file is missing
        // or can't be read.
        static std::unique_ptr<Image> Load(const std::filesystem::path& path);

        // The pixels of a PNG file, for a picture that is changed before it is drawn. Returns nothing, and writes the
        // reason to the log, if the file is missing or can't be read.
        static std::optional<Pixels> LoadPixels(const std::filesystem::path& path);

        // A picture from pixels in memory. The name is only used in the log.
        static std::unique_ptr<Image> FromPixels(std::string name, Pixels pixels);

        ~Image();
        Image(const Image&) = delete;
        Image& operator=(const Image&) = delete;

        // Size in pixels.
        int Width() const;
        int Height() const;

        // Frees the texture. Call before RenderWare shuts down; it is rebuilt on next use.
        void ReleaseTexture() const;

    private:
        friend class Painter;

        // The texture and the part of it the picture covers: textures are padded to powers of two,
        // which every graphics card supports, so the picture may fill only the top-left part.
        RwRaster* Texture(Rect& uv) const;

        struct Impl;

        Image();

        std::unique_ptr<Impl> impl_;
    };
}
