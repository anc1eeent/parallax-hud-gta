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
        const Rect pixels = canvas_.ToScreen(rect);
        if (!texture || pixels.Width() <= 0.0f || pixels.Height() <= 0.0f)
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

        // Triangles: a fan from the center to the inner outline, then two per step for the fringe band.
        gIndices.clear();
        for (int i = 0; i < pointCount; ++i)
        {
            const int next = (i + 1) % pointCount;
            const auto innerI = static_cast<RwImVertexIndex>(1 + i);
            const auto innerNext = static_cast<RwImVertexIndex>(1 + next);
            const auto outerI = static_cast<RwImVertexIndex>(1 + pointCount + i);
            const auto outerNext = static_cast<RwImVertexIndex>(1 + pointCount + next);

            gIndices.insert(gIndices.end(), {0, innerI, innerNext});
            gIndices.insert(gIndices.end(), {innerI, innerNext, outerNext});
            gIndices.insert(gIndices.end(), {innerI, outerNext, outerI});
        }

        RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, gVertices.data(), static_cast<RwInt32>(gVertices.size()),
                                     gIndices.data(), static_cast<RwInt32>(gIndices.size()));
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

        gIndices.clear();
        for (int i = 0; i + 1 < kLines; ++i)
        {
            for (int point = 0; point < pointCount; ++point)
            {
                const int next = (point + 1) % pointCount;
                const auto outer = static_cast<RwImVertexIndex>(i * pointCount + point);
                const auto outerNext = static_cast<RwImVertexIndex>(i * pointCount + next);
                const auto inner = static_cast<RwImVertexIndex>((i + 1) * pointCount + point);
                const auto innerNext = static_cast<RwImVertexIndex>((i + 1) * pointCount + next);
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
        if (!style.font || text.empty() || style.color.a == 0)
        {
            return;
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
        if (!atlas || gGlyphs.empty())
        {
            return;
        }

        // Four corners and two triangles per letter, all in one draw call.
        gVertices.resize(gGlyphs.size() * 4);
        gIndices.clear();
        for (std::size_t i = 0; i < gGlyphs.size(); ++i)
        {
            const Rect& p = gGlyphs[i].pixels;
            const Rect& uv = gGlyphs[i].uv;
            RwIm2DVertex* v = &gVertices[i * 4];
            SetVertex(v[0], p.left, p.top, style.color, screenZ_, recipCameraZ_, uv.left, uv.top);
            SetVertex(v[1], p.right, p.top, style.color, screenZ_, recipCameraZ_, uv.right, uv.top);
            SetVertex(v[2], p.right, p.bottom, style.color, screenZ_, recipCameraZ_, uv.right, uv.bottom);
            SetVertex(v[3], p.left, p.bottom, style.color, screenZ_, recipCameraZ_, uv.left, uv.bottom);

            const auto first = static_cast<RwImVertexIndex>(i * 4);
            gIndices.insert(gIndices.end(), {first, static_cast<RwImVertexIndex>(first + 1),
                                             static_cast<RwImVertexIndex>(first + 2), first,
                                             static_cast<RwImVertexIndex>(first + 2),
                                             static_cast<RwImVertexIndex>(first + 3)});
        }

        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, atlas);
        RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, gVertices.data(), static_cast<RwInt32>(gVertices.size()),
                                     gIndices.data(), static_cast<RwInt32>(gIndices.size()));
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
    }
}
