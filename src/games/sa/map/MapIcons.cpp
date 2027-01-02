#include "games/sa/map/MapIcons.h"

#include <plugin.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "core/Module.h"
#include "core/render/Image.h"
#include "core/render/Pixels.h"
#include "games/sa/GameLoop.h"

namespace parallax::sa::map_icons
{
    namespace
    {
        using render::Color;
        using render::Image;
        using render::ImagePiece;
        using render::Painter;
        using render::PixelArea;
        using render::Pixels;
        using render::Rect;
        using render::Vec2;

        // The picture in the file, as tools/art/map_icons.py lays it out.
        constexpr int kFileScale = 4; // pixels for one unit of the canvas
        constexpr int kSignSide = 24;
        constexpr int kSignsInRow = 10;
        constexpr int kSignRows = 11; // the last rows hold the signs of More Radar Icons
        constexpr int kSignCount = kSignsInRow * kSignRows;
        constexpr int kShapeWidth = 40;
        constexpr int kShapeHeight = 44;

        struct ShapeLayout
        {
            Vec2 anchor;      // the point that touches the place
            Vec2 signCenter;
        };
        // In the order of Shape.
        constexpr std::array<ShapeLayout, 6> kShapes{{
            {{20.0f, 39.0f}, {20.0f, 19.0f}},
            {{20.0f, 39.0f}, {20.0f, 18.6f}},
            {{20.0f, 39.0f}, {20.0f, 19.0f}},
            {{20.0f, 39.0f}, {20.0f, 18.4f}},
            {{20.0f, 22.0f}, {20.0f, 22.0f}},
            {{20.0f, 22.0f}, {20.0f, 22.0f}},
        }};

        constexpr Color kSignColor = Color::FromHex(0x15181A);

        // The picture as it is needed now: every cell has a whole number of pixels, one for each of the screen.
        struct Sheet
        {
            float scale = 0.0f;
            int signSide = 0;
            int shapeWidth = 0;
            int shapeHeight = 0;
            std::unique_ptr<Image> image; // null if the file can't be used

            PixelArea Sign(int sign) const
            {
                return {sign % kSignsInRow * signSide, sign / kSignsInRow * signSide, signSide, signSide};
            }

            PixelArea ShapeArea(int shape) const
            {
                return {shape * shapeWidth, kSignRows * signSide, shapeWidth, shapeHeight};
            }
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        Sheet& Current()
        {
            static Sheet sheet;
            return sheet;
        }

        Sheet MakeSheet(float scale)
        {
            Sheet sheet;
            sheet.scale = scale;
            const std::optional<Pixels> file = Image::LoadPixels(AssetDirectory() / "ui" / "map" / "icons.png");
            const auto pixels = [scale](int units) { return static_cast<int>(std::lround(units * scale)); };
            sheet.signSide = pixels(kSignSide);
            sheet.shapeWidth = pixels(kShapeWidth);
            sheet.shapeHeight = pixels(kShapeHeight);

            const PixelArea lastShape = sheet.ShapeArea(static_cast<int>(kShapes.size()) - 1);
            Pixels made;
            made.width = std::max(kSignsInRow * sheet.signSide, lastShape.x + lastShape.width);
            made.height = lastShape.y + lastShape.height;
            if (!file || file->width < kShapeWidth * static_cast<int>(kShapes.size()) * kFileScale ||
                file->height < (kSignRows * kSignSide + kShapeHeight) * kFileScale || sheet.signSide < 1)
            {
                return sheet;
            }
            made.rgba.resize(static_cast<std::size_t>(made.width) * made.height * 4);
            const auto copy = [&](int x, int y, int width, int height, const PixelArea& to)
            { CopyScaled(*file, {x * kFileScale, y * kFileScale, width * kFileScale, height * kFileScale}, made, to); };
            for (int sign = 0; sign < kSignCount; ++sign)
            {
                copy(sign % kSignsInRow * kSignSide, sign / kSignsInRow * kSignSide, kSignSide, kSignSide,
                     sheet.Sign(sign));
            }
            for (int shape = 0; shape < static_cast<int>(kShapes.size()); ++shape)
            {
                copy(shape * kShapeWidth, kSignRows * kSignSide, kShapeWidth, kShapeHeight, sheet.ShapeArea(shape));
            }
            sheet.image = Image::FromPixels("map icons", std::move(made));
            return sheet;
        }

        // Made again only when the resolution changes.
        const Sheet& SheetFor(const Painter& painter)
        {
            Sheet& sheet = Current();
            const float scale = painter.GetCanvas().Scale();
            if (sheet.scale != scale)
            {
                sheet = MakeSheet(scale);
            }
            return sheet;
        }

        // `corner` is where the top left corner of the cell goes at full size, measured from `place`.
        ImagePiece Piece(const Sheet& sheet, const PixelArea& cell, Vec2 place, Vec2 corner, float size, Color color, bool still)
        {
            const float unit = 1.0f / sheet.scale;
            Vec2 topLeft{place.x + corner.x * size, place.y + corner.y * size};
            if (still)
            {
                topLeft = {std::round(topLeft.x * sheet.scale) * unit, std::round(topLeft.y * sheet.scale) * unit};
            }
            return {Rect::FromSize(topLeft.x, topLeft.y, cell.width * unit * size, cell.height * unit * size),
                    Rect::FromSize(static_cast<float>(cell.x), static_cast<float>(cell.y), static_cast<float>(cell.width),
                                   static_cast<float>(cell.height)),
                    color};
        }
    }

    void Install()
    {
        // The texture belongs to RenderWare and must be freed before it shuts down.
        game_loop::BeforeExit("freeing the icons of the map", [] { Current() = {}; });
    }

    void Draw(Painter& painter, std::span<const Icon> icons, bool still)
    {
        const Sheet& sheet = SheetFor(painter);
        if (!sheet.image)
        {
            return;
        }
        static std::vector<ImagePiece> pieces;
        pieces.clear();
        for (const Icon& icon : icons)
        {
            const auto shape = static_cast<std::size_t>(icon.shape);
            const auto [anchor, signCenter] = kShapes[shape];
            pieces.push_back(Piece(sheet, sheet.ShapeArea(static_cast<int>(shape)), icon.place, {-anchor.x, -anchor.y},
                                   icon.size, icon.color.Faded(icon.opacity), still));
            if (icon.picture)
            {
                // It lies between the icons before and after it, so those before go first.
                painter.DrawImagePieces(*sheet.image, pieces);
                pieces.clear();
                const Vec2 center{icon.place.x + (signCenter.x - anchor.x) * icon.size,
                                  icon.place.y + (signCenter.y - anchor.y) * icon.size};
                DrawPicture(painter, center, icon.picture, icon.size, icon.opacity);
            }
            else if (icon.sign > kNoSign && icon.sign < kSignCount)
            {
                constexpr float kHalf = kSignSide * 0.5f;
                pieces.push_back(Piece(sheet, sheet.Sign(icon.sign), icon.place,
                                       {signCenter.x - anchor.x - kHalf, signCenter.y - anchor.y - kHalf}, icon.size,
                                       kSignColor.Faded(icon.opacity), still));
            }
        }
        painter.DrawImagePieces(*sheet.image, pieces);
    }

    void DrawSign(Painter& painter, Vec2 center, int sign, float size, Color color)
    {
        const Sheet& sheet = SheetFor(painter);
        if (!sheet.image || sign <= kNoSign || sign >= kSignCount)
        {
            return;
        }
        constexpr float kHalf = kSignSide * 0.5f;
        const ImagePiece piece = Piece(sheet, sheet.Sign(sign), center, {-kHalf, -kHalf}, size, color, true);
        painter.DrawImagePieces(*sheet.image, {&piece, 1});
    }

    void DrawPicture(Painter& painter, Vec2 center, RwTexture* picture, float size, float opacity)
    {
        constexpr float kSide = 21.0f; // these pictures fill their square, and signs have a margin
        const float half = kSide * 0.5f * size;
        painter.DrawRaster({center.x - half, center.y - half, center.x + half, center.y + half}, picture->raster,
                           render::colors::kWhite.Faded(opacity));
    }
}
