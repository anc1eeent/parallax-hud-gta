#include "core/render/Image.h"

#include <RenderWare.h>

#include <stb/stb_image.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/Module.h"

namespace parallax::render
{
    namespace
    {
        // How long to wait before trying again to create a texture that failed.
        using Clock = std::chrono::steady_clock;
        constexpr auto kRetryDelay = std::chrono::seconds(1);
    }

    struct Image::Impl
    {
        std::string name;
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> rgba; // straight (not premultiplied) alpha, top row first

        RwRaster* raster = nullptr;
        std::optional<Clock::time_point> retryAt; // set after a failed attempt to create the texture
        int textureWidth = 0;
        int textureHeight = 0;

        void DestroyRaster()
        {
            if (raster && !ProgramEnds())
            {
                RwRasterDestroy(raster);
            }
            raster = nullptr;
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

    std::optional<Pixels> Image::LoadPixels(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            log::Error("Image {}: file not found", path.string());
            return std::nullopt;
        }
        const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

        Pixels result;
        int channels = 0;
        stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &result.width,
                                                &result.height, &channels, STBI_rgb_alpha);
        if (!pixels)
        {
            log::Error("Image {}: can't read it ({})", path.string(), stbi_failure_reason());
            return std::nullopt;
        }
        result.rgba.assign(pixels, pixels + static_cast<std::size_t>(result.width) * result.height * 4);
        stbi_image_free(pixels);
        return result;
    }

    std::unique_ptr<Image> Image::Load(const std::filesystem::path& path)
    {
        std::optional<Pixels> pixels = LoadPixels(path);
        if (!pixels)
        {
            return nullptr;
        }
        std::unique_ptr<Image> image = FromPixels(path.filename().string(), std::move(*pixels));
        log::Info("Image {}: {}x{}", image->impl_->name, image->impl_->width, image->impl_->height);
        return image;
    }

    std::unique_ptr<Image> Image::FromPixels(std::string name, Pixels pixels)
    {
        std::unique_ptr<Image> image(new Image());
        image->impl_->name = std::move(name);
        image->impl_->width = pixels.width;
        image->impl_->height = pixels.height;
        image->impl_->rgba = std::move(pixels.rgba);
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
        impl_->retryAt.reset();
    }

    RwRaster* Image::Texture(Rect& uv) const
    {
        Impl& image = *impl_;
        if (!image.raster && (!image.retryAt || Clock::now() >= *image.retryAt))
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
                image.retryAt.reset();
                log::Info("Image {}: {}x{} texture", image.name, image.textureWidth, image.textureHeight);
            }
            else
            {
                // This can happen for a moment, while Direct3D restarts for example, so it is tried again
                // later, but not every frame, and logged only the first time.
                if (!image.retryAt)
                {
                    log::Error("Image {}: could not create a {}x{} texture, will retry", image.name,
                               image.textureWidth, image.textureHeight);
                }
                image.DestroyRaster();
                image.retryAt = Clock::now() + kRetryDelay;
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
