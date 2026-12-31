#include "core/render/Painter.h"

#include <RenderWare.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace parallax::render
{
    namespace
    {
        // Every render state a Painter changes. The game's values are saved in the constructor and
        // restored in the destructor, in this order.
        constexpr std::array<RwRenderState, 13> kStates{
            rwRENDERSTATETEXTURERASTER,
            rwRENDERSTATETEXTUREFILTER,
            rwRENDERSTATETEXTUREADDRESS,
            rwRENDERSTATEVERTEXALPHAENABLE,
            rwRENDERSTATESRCBLEND,
            rwRENDERSTATEDESTBLEND,
            rwRENDERSTATEZTESTENABLE,
            rwRENDERSTATEZWRITEENABLE,
            rwRENDERSTATESHADEMODE,
            rwRENDERSTATECULLMODE,
            rwRENDERSTATEFOGENABLE,
            rwRENDERSTATEALPHATESTFUNCTION,
            rwRENDERSTATEALPHATESTFUNCTIONREF,
        };

        // RenderWare passes every render state value through a void*, whatever its real type.
        void* StateValue(std::uintptr_t value)
        {
            return reinterpret_cast<void*>(value);
        }

        // Direct3D 9 puts the centers of pixels at whole-number coordinates, while our layout treats a
        // pixel as the square between two whole numbers. Shifting every vertex by half a pixel lines the
        // two up, so soft edges (and, later, textures) land exactly on the pixels they are meant for.
        constexpr float kPixelCenterOffset = -0.5f;

        // Width of the soft edge around curved shapes, in pixels. One pixel is enough to hide the stair
        // steps of a hard edge without looking blurry.
        constexpr float kFringeWidth = 1.0f;

        // Vertex and index storage for the current shape, reused between shapes to avoid allocations.
        std::vector<RwIm2DVertex> gVertices;
        std::vector<RwImVertexIndex> gIndices;
        std::vector<Font::GlyphQuad> gGlyphs;

        // RenderWare's driver for Direct3D 9 silently leaves out a drawing with more than 10000 indices or 9362
        // vertices. A rectangle takes six indices and four vertices.
        constexpr std::size_t kMostQuads = 1600;

        // Fills one Im2D vertex at a position in screen pixels; u and v are the texture coordinates.
        void SetVertex(RwIm2DVertex& vertex, float x, float y, Color color, float screenZ, float recipCameraZ,
                       float u = 0.0f, float v = 0.0f)
        {
            RwIm2DVertexSetScreenX(&vertex, x + kPixelCenterOffset);
            RwIm2DVertexSetScreenY(&vertex, y + kPixelCenterOffset);
            RwIm2DVertexSetScreenZ(&vertex, screenZ);
            RwIm2DVertexSetRecipCameraZ(&vertex, recipCameraZ);
            RwIm2DVertexSetIntRGBA(&vertex, color.r, color.g, color.b, color.a);
            RwIm2DVertexSetU(&vertex, u, recipCameraZ);
            RwIm2DVertexSetV(&vertex, v, recipCameraZ);
        }
    }

    Painter::Painter(const Canvas& canvas)
        : canvas_(canvas)
    {
        static_assert(kStates.size() == kSavedStateCount, "kSavedStateCount must match the list of render states");

        for (std::size_t i = 0; i < kStates.size(); ++i)
        {
            RwRenderStateGet(kStates[i], &savedStates_[i]);
        }

        // Flat colors with per-vertex transparency, drawn over everything, both triangle windings visible.
        // Text and pictures switch the texture on for their own draw call and back off afterwards.
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
        RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, StateValue(rwFILTERLINEAR));
        RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, StateValue(rwTEXTUREADDRESSCLAMP));
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, StateValue(TRUE));
        RwRenderStateSet(rwRENDERSTATESRCBLEND, StateValue(rwBLENDSRCALPHA));
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, StateValue(rwBLENDINVSRCALPHA));
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, StateValue(FALSE));
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, StateValue(FALSE));
        RwRenderStateSet(rwRENDERSTATESHADEMODE, StateValue(rwSHADEMODEGOURAUD));
        RwRenderStateSet(rwRENDERSTATECULLMODE, StateValue(rwCULLMODECULLNONE));
        RwRenderStateSet(rwRENDERSTATEFOGENABLE, StateValue(FALSE));
        // The game sometimes leaves an alpha test on that throws away faint pixels; keep everything
        // that is not fully transparent, so faint panels and soft edges survive.
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, StateValue(rwALPHATESTFUNCTIONGREATER));
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, StateValue(0));

        // Im2D vertices are already in screen space; depth is unused with the depth test off, but the
        // values must still be valid. The game's own 2D drawing uses the same ones.
        screenZ_ = RwIm2DGetNearScreenZ();
        if (const RwCamera* camera = RwCameraGetCurrentCamera())
        {
            recipCameraZ_ = 1.0f / RwCameraGetNearClipPlane(camera);
        }
    }

    Painter::~Painter()
    {
        for (std::size_t i = 0; i < kStates.size(); ++i)
        {
            RwRenderStateSet(kStates[i], savedStates_[i]);
        }
    }

    void Painter::FillRect(const Rect& rect, Color color)
    {
        FillRect(rect, color, color, color, color);
    }

    void Painter::FillRect(const Rect& rect, Color topLeft, Color topRight, Color bottomRight, Color bottomLeft)
    {
        FillScreenRect(canvas_.ToScreen(rect), topLeft, topRight, bottomRight, bottomLeft);
    }

    void Painter::FillVerticalGradient(const Rect& rect, Color top, Color bottom)
    {
        FillRect(rect, top, top, bottom, bottom);
    }

    void Painter::FillHorizontalGradient(const Rect& rect, Color left, Color right)
    {
        FillRect(rect, left, right, right, left);
    }

    void Painter::StrokeRect(const Rect& rect, float thickness, Color color)
    {
        // Four bars along the inside of the edges, measured in whole pixels so all four are equally thick.
        const Rect outer = canvas_.ToScreen(rect);
        const float t = std::max(1.0f, std::round(canvas_.ToScreen(thickness)));
        if (outer.Width() <= 2.0f * t || outer.Height() <= 2.0f * t)
        {
            FillScreenRect(outer, color, color, color, color);
            return;
        }

        FillScreenRect({outer.left, outer.top, outer.right, outer.top + t}, color, color, color, color);
        FillScreenRect({outer.left, outer.bottom - t, outer.right, outer.bottom}, color, color, color, color);
        FillScreenRect({outer.left, outer.top + t, outer.left + t, outer.bottom - t}, color, color, color, color);
        FillScreenRect({outer.right - t, outer.top + t, outer.right, outer.bottom - t}, color, color, color, color);
    }

    void Painter::FillQuad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color color)
    {
        if (color.a == 0)
        {
            return;
        }
        std::array<RwIm2DVertex, 4> vertices{};
        const std::array<Vec2, 4> corners{canvas_.ToScreen(a), canvas_.ToScreen(b), canvas_.ToScreen(c),
                                          canvas_.ToScreen(d)};
        for (std::size_t i = 0; i < vertices.size(); ++i)
        {
            SetVertex(vertices[i], corners[i].x, corners[i].y, color, screenZ_, recipCameraZ_);
        }
        RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, vertices.data(), static_cast<RwInt32>(vertices.size()));
    }

    void Painter::ScaleColors(const Rect& rect, float factor)
    {
        // Blending multiplies the source color by one factor and the picture behind it by another, and
        // adds the two. With the source color c and the picture p:
        //   darker:   c * 0 + p * c = p * c
        //   brighter: c * p + p * 1 = p * (1 + c)
        const bool brighter = factor > 1.0f;
        const float amount = std::clamp(brighter ? factor - 1.0f : factor, 0.0f, 1.0f);
        const auto level = static_cast<std::uint8_t>(std::lround(amount * 255.0f));

        RwRenderStateSet(rwRENDERSTATESRCBLEND, StateValue(brighter ? rwBLENDDESTCOLOR : rwBLENDZERO));
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, StateValue(brighter ? rwBLENDONE : rwBLENDSRCCOLOR));
        FillRect(rect, Color{level, level, level, 255});
        RwRenderStateSet(rwRENDERSTATESRCBLEND, StateValue(rwBLENDSRCALPHA));
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, StateValue(rwBLENDINVSRCALPHA));
    }

    void Painter::DrawImage(const Rect& rect, const Image& image, Color tint)
    {
        if (tint.a == 0)
        {
            return;
        }
        Rect uv;
        RwRaster* texture = image.Texture(uv);
        DrawTexture(rect, texture, uv, tint);
    }

    void Painter::DrawRaster(const Rect& rect, RwRaster* raster, Color tint)
    {
        DrawTexture(rect, raster, {0.0f, 0.0f, 1.0f, 1.0f}, tint);
    }

    void Painter::DrawTexture(const Rect& rect, RwRaster* texture, const Rect& uv, Color tint)
    {
        const Rect pixels = canvas_.ToScreen(rect);
        if (!texture || tint.a == 0 || pixels.Width() <= 0.0f || pixels.Height() <= 0.0f)
        {
            return;
        }

        std::array<RwIm2DVertex, 4> vertices{};
        SetVertex(vertices[0], pixels.left, pixels.top, tint, screenZ_, recipCameraZ_, uv.left, uv.top);
        SetVertex(vertices[1], pixels.right, pixels.top, tint, screenZ_, recipCameraZ_, uv.right, uv.top);
        SetVertex(vertices[2], pixels.right, pixels.bottom, tint, screenZ_, recipCameraZ_, uv.right, uv.bottom);
        SetVertex(vertices[3], pixels.left, pixels.bottom, tint, screenZ_, recipCameraZ_, uv.left, uv.bottom);

        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, texture);
        RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, vertices.data(), static_cast<RwInt32>(vertices.size()));
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
    }

    void Painter::DrawImagePieces(const Image& image, std::span<const ImagePiece> pieces)
    {
        Rect whole;
        RwRaster* texture = pieces.empty() ? nullptr : image.Texture(whole);
        if (!texture)
        {
            return;
        }
        const float scaleU = whole.right / static_cast<float>(image.Width());
        const float scaleV = whole.bottom / static_cast<float>(image.Height());
        gVertices.clear();
        for (const ImagePiece& piece : pieces)
        {
            if (piece.tint.a == 0)
            {
                continue;
            }
            const Vec2 topLeft = canvas_.ToScreen(Vec2{piece.target.left, piece.target.top});
            const Vec2 bottomRight = canvas_.ToScreen(Vec2{piece.target.right, piece.target.bottom});
            AddQuad({topLeft.x, topLeft.y, bottomRight.x, bottomRight.y},
                    {piece.part.left * scaleU, piece.part.top * scaleV, piece.part.right * scaleU,
                     piece.part.bottom * scaleV},
                    piece.tint);
        }
        DrawQuads(texture);
    }

    void Painter::FillRoundedRect(const Rect& rect, float radius, Color color)
    {
        const Rect pixels = canvas_.ToScreen(rect);
        const float r = std::min({canvas_.ToScreen(radius), pixels.Width() * 0.5f, pixels.Height() * 0.5f});
        if (r < 1.0f)
        {
            FillScreenRect(pixels, color, color, color, color);
            return;
        }
        if (color.a == 0)
        {
            return;
        }

        // The outline is traced clockwise as four quarter circles; the straight edges are the gaps
        // between them. More segments for bigger corners keeps the curve smooth at any size.
        const int segments = std::clamp(static_cast<int>(std::ceil(r * 0.5f)) + 2, 3, 24);
        const int pointsPerCorner = segments + 1;
        const int pointCount = pointsPerCorner * 4;

        struct Corner
        {
            float centerX;
            float centerY;
            float startAngle;
        };
        constexpr float kQuarter = std::numbers::pi_v<float> * 0.5f;
        const std::array<Corner, 4> corners{{
            {pixels.right - r, pixels.top + r, -kQuarter},       // top right: from straight up to straight right
            {pixels.right - r, pixels.bottom - r, 0.0f},         // bottom right
            {pixels.left + r, pixels.bottom - r, kQuarter},      // bottom left
            {pixels.left + r, pixels.top + r, 2.0f * kQuarter},  // top left
        }};

        // Vertex 0 is the center. Then every outline point twice: once half a fringe inside the edge
        // with the full color, once half a fringe outside it, fully transparent. The band between the
        // two fades the edge out smoothly.
        gVertices.resize(1 + 2 * pointCount);
        const Color clear = color.WithAlpha(0);
        SetVertex(gVertices[0], (pixels.left + pixels.right) * 0.5f, (pixels.top + pixels.bottom) * 0.5f, color,
                  screenZ_, recipCameraZ_);
        const float inner = r - kFringeWidth * 0.5f;
        const float outer = r + kFringeWidth * 0.5f;
        int point = 0;
        for (const Corner& corner : corners)
        {
            for (int step = 0; step <= segments; ++step, ++point)
            {
                const float angle = corner.startAngle + kQuarter * static_cast<float>(step) / segments;
                const float dx = std::cos(angle);
                const float dy = std::sin(angle);
                SetVertex(gVertices[1 + point], corner.centerX + dx * inner, corner.centerY + dy * inner, color,
                          screenZ_, recipCameraZ_);
                SetVertex(gVertices[1 + pointCount + point], corner.centerX + dx * outer,
                          corner.centerY + dy * outer, clear, screenZ_, recipCameraZ_);
            }
        }

        DrawFan(pointCount);
    }

    void Painter::StrokeRoundedRect(const Rect& rect, float radius, float thickness, Color color)
    {
        const Rect pixels = canvas_.ToScreen(rect);
        const float t = std::max(1.0f, canvas_.ToScreen(thickness));
        if (color.a == 0 || pixels.Width() <= 2.0f * t || pixels.Height() <= 2.0f * t)
        {
            return;
        }
        const float r = std::clamp(canvas_.ToScreen(radius), t, std::min(pixels.Width(), pixels.Height()) * 0.5f);
        const int segments = std::clamp(static_cast<int>(std::ceil(r * 0.5f)) + 2, 3, 24);
        const int pointCount = (segments + 1) * 4;

        // Four closed lines side by side, from outside to inside: clear, solid, solid, clear. The outer and the
        // inner band are the soft edges, the one between them is the outline itself.
        constexpr int kLines = 4;
        const std::array<float, kLines> radii{r + kFringeWidth * 0.5f, r - kFringeWidth * 0.5f,
                                              r - t + kFringeWidth * 0.5f, r - t - kFringeWidth * 0.5f};
        const Color clear = color.WithAlpha(0);
        gVertices.resize(static_cast<std::size_t>(kLines) * pointCount);
        constexpr float kQuarter = std::numbers::pi_v<float> * 0.5f;
        for (int corner = 0; corner < 4; ++corner)
        {
            // Top right, bottom right, bottom left, top left.
            const float centerX = corner < 2 ? pixels.right - r : pixels.left + r;
            const float centerY = corner == 1 || corner == 2 ? pixels.bottom - r : pixels.top + r;
            for (int step = 0; step <= segments; ++step)
            {
                const int point = corner * (segments + 1) + step;
                const float angle = kQuarter * (static_cast<float>(corner - 1) + static_cast<float>(step) / segments);
                for (int i = 0; i < kLines; ++i)
                {
                    SetVertex(gVertices[i * pointCount + point], centerX + std::cos(angle) * radii[i],
                              centerY + std::sin(angle) * radii[i], i == 1 || i == 2 ? color : clear, screenZ_,
                              recipCameraZ_);
                }
            }
        }

        DrawBands(kLines, pointCount, true);
    }

    void Painter::StrokeArc(Vec2 center, float radius, float thickness, float fromAngle, float toAngle, Color color)
    {
        const Vec2 middle = canvas_.ToScreen(center);
        const float r = canvas_.ToScreen(radius);
        const float t = std::max(1.0f, canvas_.ToScreen(thickness));
        if (color.a == 0 || r <= t || toAngle <= fromAngle)
        {
            return;
        }
        const int segments = std::clamp(static_cast<int>(std::ceil(r * (toAngle - fromAngle) * 0.25f)) + 2, 3, 64);
        // One more point at each end, a soft edge away.
        const int pointCount = segments + 3;
        const float endFringe = kFringeWidth / r;

        // The same four lines as in StrokeRoundedRect.
        constexpr int kLines = 4;
        const float half = t * 0.5f;
        const std::array<float, kLines> radii{r + half + kFringeWidth * 0.5f, r + half - kFringeWidth * 0.5f,
                                              r - half + kFringeWidth * 0.5f, r - half - kFringeWidth * 0.5f};
        const Color clear = color.WithAlpha(0);
        gVertices.resize(static_cast<std::size_t>(kLines) * pointCount);
        for (int point = 0; point < pointCount; ++point)
        {
            const bool end = point == 0 || point == pointCount - 1;
            const float angle = point == 0 ? fromAngle - endFringe
                                : end      ? toAngle + endFringe
                                           : std::lerp(fromAngle, toAngle, static_cast<float>(point - 1) / segments);
            for (int i = 0; i < kLines; ++i)
            {
                SetVertex(gVertices[i * pointCount + point], middle.x + std::cos(angle) * radii[i],
                          middle.y + std::sin(angle) * radii[i], !end && (i == 1 || i == 2) ? color : clear, screenZ_,
                          recipCameraZ_);
            }
        }
        DrawBands(kLines, pointCount, false);
    }

    void Painter::FillPolygon(std::span<const Vec2> corners, Color color)
    {
        const int count = static_cast<int>(corners.size());
        if (color.a == 0 || count < 3)
        {
            return;
        }
        static std::vector<Vec2> pixels;
        pixels.clear();
        Vec2 middle;
        for (const Vec2 corner : corners)
        {
            const Vec2 pixel = canvas_.ToScreen(corner);
            pixels.push_back(pixel);
            middle.x += pixel.x / static_cast<float>(count);
            middle.y += pixel.y / static_cast<float>(count);
        }
        // Twice the area. Its sign tells which way around the corners go, and so which side is outside.
        float area = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const Vec2 a = pixels[i];
            const Vec2 b = pixels[(i + 1) % count];
            area += a.x * b.y - b.x * a.y;
        }
        const float side = area < 0.0f ? -1.0f : 1.0f;
        const auto outward = [&](int from)
        {
            const Vec2 a = pixels[from];
            const Vec2 b = pixels[(from + 1) % count];
            const float length = std::max(std::hypot(b.x - a.x, b.y - a.y), 0.001f);
            return Vec2{(b.y - a.y) / length * side, (a.x - b.x) / length * side};
        };

        // As in FillRoundedRect: the center, then every corner half a fringe inside the edge and half a fringe
        // outside it. A corner moves along the middle between its two edges, farther the sharper it is.
        constexpr float kSharpest = 0.3f;
        gVertices.resize(1 + 2 * static_cast<std::size_t>(count));
        SetVertex(gVertices[0], middle.x, middle.y, color, screenZ_, recipCameraZ_);
        for (int i = 0; i < count; ++i)
        {
            const Vec2 before = outward((i + count - 1) % count);
            const Vec2 after = outward(i);
            Vec2 way{before.x + after.x, before.y + after.y};
            const float length = std::max(std::hypot(way.x, way.y), 0.001f);
            way = {way.x / length, way.y / length};
            const float reach = kFringeWidth * 0.5f / std::max(way.x * after.x + way.y * after.y, kSharpest);
            SetVertex(gVertices[1 + i], pixels[i].x - way.x * reach, pixels[i].y - way.y * reach, color, screenZ_,
                      recipCameraZ_);
            SetVertex(gVertices[1 + count + i], pixels[i].x + way.x * reach, pixels[i].y + way.y * reach,
                      color.WithAlpha(0), screenZ_, recipCameraZ_);
        }
        DrawFan(count);
    }

    void Painter::DrawFan(int points)
    {
        gIndices.clear();
        for (int i = 0; i < points; ++i)
        {
            const int next = (i + 1) % points;
            const auto innerI = static_cast<RwImVertexIndex>(1 + i);
            const auto innerNext = static_cast<RwImVertexIndex>(1 + next);
            const auto outerI = static_cast<RwImVertexIndex>(1 + points + i);
            const auto outerNext = static_cast<RwImVertexIndex>(1 + points + next);

            gIndices.insert(gIndices.end(), {0, innerI, innerNext});
            gIndices.insert(gIndices.end(), {innerI, innerNext, outerNext});
            gIndices.insert(gIndices.end(), {innerI, outerNext, outerI});
        }
        RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, gVertices.data(), static_cast<RwInt32>(gVertices.size()),
                                     gIndices.data(), static_cast<RwInt32>(gIndices.size()));
    }

    void Painter::DrawBands(int lines, int points, bool closed)
    {
        gIndices.clear();
        const int steps = closed ? points : points - 1;
        for (int i = 0; i + 1 < lines; ++i)
        {
            for (int point = 0; point < steps; ++point)
            {
                const int next = (point + 1) % points;
                const auto outer = static_cast<RwImVertexIndex>(i * points + point);
                const auto outerNext = static_cast<RwImVertexIndex>(i * points + next);
                const auto inner = static_cast<RwImVertexIndex>((i + 1) * points + point);
                const auto innerNext = static_cast<RwImVertexIndex>((i + 1) * points + next);
                gIndices.insert(gIndices.end(), {outer, outerNext, innerNext, outer, innerNext, inner});
            }
        }
        RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, gVertices.data(), static_cast<RwInt32>(gVertices.size()),
                                     gIndices.data(), static_cast<RwInt32>(gIndices.size()));
    }

    void Painter::FillScreenRect(const Rect& pixels, Color topLeft, Color topRight, Color bottomRight, Color bottomLeft)
    {
        if (pixels.Width() <= 0.0f || pixels.Height() <= 0.0f)
        {
            return;
        }
        if (topLeft.a == 0 && topRight.a == 0 && bottomRight.a == 0 && bottomLeft.a == 0)
        {
            return;
        }

        std::array<RwIm2DVertex, 4> vertices{};
        const std::array<float, 4> xs{pixels.left, pixels.right, pixels.right, pixels.left};
        const std::array<float, 4> ys{pixels.top, pixels.top, pixels.bottom, pixels.bottom};
        const std::array<Color, 4> colors{topLeft, topRight, bottomRight, bottomLeft};
        for (std::size_t i = 0; i < vertices.size(); ++i)
        {
            SetVertex(vertices[i], xs[i], ys[i], colors[i], screenZ_, recipCameraZ_);
        }

        // Corners in order around the rectangle: a fan of two triangles from the top-left corner.
        RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, vertices.data(), static_cast<RwInt32>(vertices.size()));
    }

    float Painter::MeasureString(std::string_view text, const TextStyle& style) const
    {
        return style.font ? style.font->MeasureWidth(text, style.size, style.tracking) : 0.0f;
    }

    void Painter::DrawStringInRect(const Rect& rect, std::string_view text, const TextStyle& style, TextAlign align)
    {
        if (!style.font)
        {
            return;
        }
        const float x = align == TextAlign::Left    ? rect.left
                        : align == TextAlign::Right ? rect.right
                                                    : (rect.left + rect.right) * 0.5f;
        const float capTop = rect.top + (rect.Height() - style.font->CapHeight(style.size)) * 0.5f;
        DrawString({x, capTop}, text, style, align);
    }

    void Painter::DrawString(Vec2 position, std::string_view text, const TextStyle& style, TextAlign align)
    {
        if (RwRaster* atlas = LayOutString(position, text, style, align))
        {
            gVertices.clear();
            AddLetters({}, style.color);
            DrawQuads(atlas);
        }
    }

    void Painter::DrawOutlinedString(Vec2 position, std::string_view text, const TextStyle& style,
                                     const TextOutline& outline, TextAlign align)
    {
        RwRaster* atlas = LayOutString(position, text, style, align);
        if (!atlas)
        {
            return;
        }
        // The outline is the same text under it in another color, moved a little in every direction.
        constexpr float kSlanted = std::numbers::sqrt2_v<float> * 0.5f;
        constexpr std::array<Vec2, 8> kWays{{{-1.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, -1.0f}, {0.0f, 1.0f},
                                             {-kSlanted, -kSlanted}, {kSlanted, -kSlanted}, {-kSlanted, kSlanted},
                                             {kSlanted, kSlanted}}};
        const float reach = canvas_.ToScreen(outline.reach);
        gVertices.clear();
        for (const Vec2 way : kWays)
        {
            AddLetters({way.x * reach, way.y * reach}, outline.color);
        }
        AddLetters({}, style.color);
        DrawQuads(atlas);
    }

    RwRaster* Painter::LayOutString(Vec2 position, std::string_view text, const TextStyle& style, TextAlign align)
    {
        if (!style.font || text.empty() || style.color.a == 0)
        {
            return nullptr;
        }

        float left = position.x;
        if (align != TextAlign::Left)
        {
            const float width = MeasureString(text, style);
            left -= align == TextAlign::Center ? width * 0.5f : width;
        }

        // The line starts on a whole pixel and sits on a whole-pixel baseline, which keeps horizontal
        // strokes sharp. Letters after the first may fall between pixels; atlases for small text are
        // rasterized at double horizontal resolution for that.
        const float pixelSize = canvas_.ToScreen(style.size);
        const Vec2 pen{std::round(canvas_.ToScreen(left)),
                       std::round(canvas_.ToScreen(position.y + style.font->CapHeight(style.size)))};
        RwRaster* atlas = style.font->Layout(text, pixelSize, canvas_.ToScreen(style.tracking * style.size), pen, gGlyphs);
        return gGlyphs.empty() ? nullptr : atlas;
    }

    void Painter::AddQuad(const Rect& pixels, const Rect& uv, Color color)
    {
        const std::size_t first = gVertices.size();
        gVertices.resize(first + 4);
        RwIm2DVertex* v = &gVertices[first];
        SetVertex(v[0], pixels.left, pixels.top, color, screenZ_, recipCameraZ_, uv.left, uv.top);
        SetVertex(v[1], pixels.right, pixels.top, color, screenZ_, recipCameraZ_, uv.right, uv.top);
        SetVertex(v[2], pixels.right, pixels.bottom, color, screenZ_, recipCameraZ_, uv.right, uv.bottom);
        SetVertex(v[3], pixels.left, pixels.bottom, color, screenZ_, recipCameraZ_, uv.left, uv.bottom);
    }

    void Painter::AddLetters(Vec2 offset, Color color)
    {
        for (const Font::GlyphQuad& glyph : gGlyphs)
        {
            const Rect& p = glyph.pixels;
            AddQuad({p.left + offset.x, p.top + offset.y, p.right + offset.x, p.bottom + offset.y}, glyph.uv, color);
        }
    }

    void Painter::DrawQuads(RwRaster* texture)
    {
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, texture);
        const std::size_t count = gVertices.size() / 4;
        for (std::size_t first = 0; first < count; first += kMostQuads)
        {
            const std::size_t quads = std::min(count - first, kMostQuads);
            // Two triangles for every four corners.
            gIndices.clear();
            for (std::size_t i = 0; i < quads; ++i)
            {
                for (const std::size_t corner : {0, 1, 2, 0, 2, 3})
                {
                    gIndices.push_back(static_cast<RwImVertexIndex>(i * 4 + corner));
                }
            }
            RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, &gVertices[first * 4], static_cast<RwInt32>(quads * 4),
                                         gIndices.data(), static_cast<RwInt32>(gIndices.size()));
        }
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
    }
}
