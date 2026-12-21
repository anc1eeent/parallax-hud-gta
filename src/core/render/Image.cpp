#include "core/render/Image.h"

#include <RenderWare.h>

#include <stb/stb_image.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/Log.h"

namespace parallax::render
{
    struct Image::Impl
    {
        std::string name;
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> rgba; // straight (not premultiplied) alpha, top row first

        RwRaster* raster = nullptr;
        bool textureFailed = false;
        int textureWidth = 0;
        int textureHeight = 0;

        void DestroyRaster()
        {
            if (raster)
            {
                RwRasterDestroy(raster);
                raster = nullptr;
            }
        }
    };

    Image::Image()
        : impl_(std::make_unique<Impl>())
    {
    }

    Image::~Image()
    {
        impl_->DestroyRaster();
    }

    std::unique_ptr<Image> Image::Load(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            log::Error("Image {}: file not found", path.string());
            return nullptr;
        }
        const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

        int width = 0;
        int height = 0;
        int channels = 0;
        stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height,
                                                &channels, STBI_rgb_alpha);
        if (!pixels)
        {
            log::Error("Image {}: can't read it ({})", path.string(), stbi_failure_reason());
            return nullptr;
        }

        std::unique_ptr<Image> image(new Image());
        image->impl_->name = path.filename().string();
        image->impl_->width = width;
        image->impl_->height = height;
        image->impl_->rgba.assign(pixels, pixels + static_cast<std::size_t>(width) * height * 4);
        stbi_image_free(pixels);

        log::Info("Image {}: {}x{}", image->impl_->name, width, height);
        return image;
    }

    int Image::Width() const
    {
        return impl_->width;
    }

    int Image::Height() const
    {
        return impl_->height;
    }

    void Image::ReleaseTexture() const
    {
        impl_->DestroyRaster();
        impl_->textureFailed = false;
    }

    RwRaster* Image::Texture(Rect& uv) const
    {
        Impl& image = *impl_;
        if (!image.raster && !image.textureFailed)
        {
            image.textureWidth = static_cast<int>(std::bit_ceil(static_cast<unsigned>(image.width)));
            image.textureHeight = static_cast<int>(std::bit_ceil(static_cast<unsigned>(image.height)));

            constexpr RwInt32 kFlags = static_cast<RwInt32>(rwRASTERTYPETEXTURE) | static_cast<RwInt32>(rwRASTERFORMAT8888);
            image.raster = RwRasterCreate(image.textureWidth, image.textureHeight, 32, kFlags);
            RwUInt8* pixels = image.raster ? RwRasterLock(image.raster, 0, rwRASTERLOCKWRITE) : nullptr;
            if (pixels)
            {
                const int stride = RwRasterGetStride(image.raster);
                for (int y = 0; y < image.textureHeight; ++y)
                {
                    // The padding repeats the last row and column of the picture, so smooth texture
                    // sampling at the picture's edges doesn't blend in empty pixels.
                    const int sourceY = std::min(y, image.height - 1);
                    const std::uint8_t* source = image.rgba.data() + static_cast<std::ptrdiff_t>(sourceY) * image.width * 4;
                    RwUInt8* row = pixels + static_cast<std::ptrdiff_t>(y) * stride;
                    for (int x = 0; x < image.textureWidth; ++x)
                    {
                        const std::uint8_t* pixel = source + std::min(x, image.width - 1) * 4;
                        // Direct3D 9 stores 8888 pixels as blue, green, red, alpha.
                        row[x * 4 + 0] = pixel[2];
                        row[x * 4 + 1] = pixel[1];
                        row[x * 4 + 2] = pixel[0];
                        row[x * 4 + 3] = pixel[3];
                    }
                }
                RwRasterUnlock(image.raster);
                log::Info("Image {}: {}x{} texture", image.name, image.textureWidth, image.textureHeight);
            }
            else
            {
                // Remembered, so a failing texture isn't retried and logged every frame. ReleaseTexture()
                // clears it, which gives the texture another chance after a renderer restart.
                log::Error("Image {}: could not create a {}x{} texture", image.name, image.textureWidth,
                           image.textureHeight);
                image.DestroyRaster();
                image.textureFailed = true;
            }
        }

        if (image.raster)
        {
            uv = {0.0f, 0.0f, static_cast<float>(image.width) / image.textureWidth,
                  static_cast<float>(image.height) / image.textureHeight};
        }
        return image.raster;
    }
}
