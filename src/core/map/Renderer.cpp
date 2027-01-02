#include "core/map/Renderer.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/Log.h"
#include "core/render/ScreenPicture.h"

namespace parallax::map
{
    namespace
    {
        // Half of the samples must do when the video card needs more time than this for the map, and the map takes most
        // of the frame. A card that has little to do slows itself down, so a long time alone means nothing.
        constexpr float kSlowGpuMilliseconds = 5.0f;
        constexpr float kSlowGpuShare = 0.8f;
        constexpr auto kCheckInterval = std::chrono::seconds(2);
        // A picture smaller than the screen is there for the speed, so it starts with fewer samples. It can't do
        // without them: stretched over the screen, every step at an edge gets larger.
        constexpr int kMostSamplesOfReduced = 4;

        D3DMATRIX ToDirect3D(const Matrix& matrix)
        {
            return std::bit_cast<D3DMATRIX>(matrix);
        }

        // How a layer uses the depth buffer.
        enum class Depth
        {
            Write,
            Test, // hidden by what is nearer, hides nothing itself
        };

        // Which pixels a layer may fill.
        enum class Area
        {
            Everywhere,
            Land,   // everywhere, and remembers where the land is seen
            OnLand, // only where the land is seen, and every pixel once
        };

        struct Pass
        {
            Layer layer;
            Detail detail = Detail::Full;
            bool lit = false;    // by the light map, which belongs to flat things: walls carry their own shade
            float shift = 0.0f;  // how much nearer the layer counts as, in meters
            float opacity = 1.0f;
            Depth depth = Depth::Write;
            Area area = Area::Everywhere;
            std::optional<std::uint32_t> color = std::nullopt; // instead of those in its corners: 0xRRGGBB
        };

        // Roads lie almost exactly on the ground, so the depth buffer can't tell which one is on top. A layer
        // with a shift is drawn in its place but compared as if it were nearer. The shift stays below the height
        // of a bridge, or the road under it would show through.
        void SetShift(IDirect3DDevice9* device, const Camera& camera, const Look& look, float shift)
        {
            // The simplified ground of the far view follows the real one less exactly.
            const float meters = shift * std::min(1.0f + look.distance / 1500.0f, 2.4f);
            D3DMATRIX projection = ToDirect3D(camera.projection);
            projection.m[3][2] *= 1.0f + meters / camera.distance;
            device->SetTransform(D3DTS_PROJECTION, &projection);
        }

        // Small things stand beside roads, which count as nearer than they are. So small things have to do the same, or the
        // road behind a garden wall would cover its foot.
        constexpr float kDetailShift = 1.4f;

        DWORD OpacityFactor(float opacity)
        {
            return D3DCOLOR_ARGB(static_cast<int>(opacity * 255.0f), 0, 0, 0);
        }

        // The light and the cover lie over the map from above: placed by the world position instead of coordinates in
        // the vertices. Direct3D gives the position as the camera sees it, so the matrix undoes the view first.
        void PlaceFromAbove(IDirect3DDevice9* device, const Camera& camera, DWORD stage, float side)
        {
            const float scale = 1.0f / side;
            const Vector& r = camera.right;
            const Vector& u = camera.up;
            const Vector& f = camera.forward;
            const D3DMATRIX place{{{
                r.x * scale, r.y * scale, 0.0f, 0.0f,
                u.x * scale, u.y * scale, 0.0f, 0.0f,
                f.x * scale, f.y * scale, 0.0f, 0.0f,
                camera.eye.x * scale + 0.5f, camera.eye.y * scale + 0.5f, 0.0f, 1.0f,
            }}};
            device->SetTransform(static_cast<D3DTRANSFORMSTATETYPE>(D3DTS_TEXTURE0 + stage), &place);
            device->SetTextureStageState(stage, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
            device->SetTextureStageState(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
        }

        // The cover changes the color of everything below it, after the light has.
        void SetCover(IDirect3DDevice9* device, const Camera& camera, IDirect3DTexture9* cover)
        {
            device->SetTexture(1, cover);
            device->SetTextureStageState(1, D3DTSS_COLOROP, cover ? D3DTOP_BLENDTEXTUREALPHAPM : D3DTOP_DISABLE);
            device->SetTextureStageState(1, D3DTSS_ALPHAOP, cover ? D3DTOP_SELECTARG2 : D3DTOP_DISABLE);
            if (!cover)
            {
                return;
            }
            PlaceFromAbove(device, camera, 1, kCoverSide);
            constexpr std::pair<D3DTEXTURESTAGESTATETYPE, DWORD> kStageStates[] = {
                {D3DTSS_COLORARG1, D3DTA_TEXTURE}, {D3DTSS_COLORARG2, D3DTA_CURRENT},
                {D3DTSS_ALPHAARG2, D3DTA_CURRENT}, {D3DTSS_RESULTARG, D3DTA_CURRENT},
            };
            for (const auto& [state, value] : kStageStates)
            {
                device->SetTextureStageState(1, state, value);
            }
            constexpr std::pair<D3DSAMPLERSTATETYPE, DWORD> kSamplerStates[] = {
                {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP},
                {D3DSAMP_MAGFILTER, D3DTEXF_LINEAR},   {D3DSAMP_MINFILTER, D3DTEXF_LINEAR},
                {D3DSAMP_MIPFILTER, D3DTEXF_NONE},     {D3DSAMP_SRGBTEXTURE, FALSE},
            };
            for (const auto& [state, value] : kSamplerStates)
            {
                device->SetSamplerState(1, state, value);
            }
        }

        // The color of a layer comes from its corners, unless it has one for everything. On flat things the light changes it.
        void SetSurface(IDirect3DDevice9* device, const Scene& scene, const Pass& pass)
        {
            device->SetTextureStageState(0, D3DTSS_COLORARG1, pass.color ? D3DTA_TFACTOR : D3DTA_DIFFUSE);
            device->SetTexture(0, pass.lit ? scene.light.Get() : nullptr);
            // A half in the light map leaves the color as it is, more is brighter.
            device->SetTextureStageState(0, D3DTSS_COLOROP, pass.lit ? D3DTOP_MODULATE2X : D3DTOP_SELECTARG1);

            const bool transparent = pass.opacity < 1.0f || pass.layer == Layer::Tunnels;
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, transparent);
            device->SetRenderState(D3DRS_TEXTUREFACTOR, OpacityFactor(pass.opacity) | pass.color.value_or(0));
            device->SetRenderState(D3DRS_ZWRITEENABLE, pass.depth == Depth::Write);

            device->SetRenderState(D3DRS_STENCILENABLE, pass.area != Area::Everywhere);
            const bool marks = pass.area == Area::Land;
            device->SetRenderState(D3DRS_STENCILFUNC, marks ? D3DCMP_ALWAYS : D3DCMP_EQUAL);
            device->SetRenderState(D3DRS_STENCILPASS, marks ? D3DSTENCILOP_REPLACE : D3DSTENCILOP_INCRSAT);
        }

        void DrawLayer(IDirect3DDevice9* device, const Scene& scene, const Camera& camera, const Look& look,
                       const Pass& pass, std::span<const Tile* const> tiles, Renderer::Stats& stats)
        {
            SetSurface(device, scene, pass);
            SetShift(device, camera, look, pass.shift);
            const std::size_t layer = static_cast<std::size_t>(pass.layer);
            for (const Tile* tile : tiles)
            {
                const std::uint32_t first = tile->firstPart[layer];
                const std::uint32_t end = tile->firstPart[layer + 1];
                if (first == end)
                {
                    continue;
                }
                device->SetStreamSource(0, tile->vertices.Get(), 0, sizeof(Vertex));
                device->SetIndices(tile->indices.Get());
                for (std::uint32_t i = first; i < end; ++i)
                {
                    const Part& part = tile->parts[i];
                    const UINT triangles = part.indexCount / 3;
                    device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, static_cast<INT>(part.firstVertex), 0,
                                                 part.vertexCount, part.firstIndex, triangles);
                    stats.triangles += triangles;
                    ++stats.drawCalls;
                }
            }
        }

        // The screen has the color of water before anything is drawn, so nobody sees a gap at the shore. Under a cover
        // that color would shine out, and this sheet below everything gives the cover to it as well.
        void DrawBackground(IDirect3DDevice9* device, const Scene& scene, const Camera& camera, const Look& look,
                            Renderer::Stats& stats)
        {
            constexpr float kFar = 30000.0f;
            constexpr float kDepth = -200.0f;
            const std::uint32_t color = scene.waterColor;
            const Vertex corners[] = {{-kFar, -kFar, kDepth, color}, {kFar, -kFar, kDepth, color},
                                      {-kFar, kFar, kDepth, color}, {kFar, kFar, kDepth, color}};
            device->SetTexture(0, nullptr);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            SetShift(device, camera, look, 0.0f);
            device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Vertex));
            stats.triangles += 2;
            ++stats.drawCalls;
        }

        // The sheets of bars take their holes from a picture. Far away the bars of its smaller levels melt into an
        // even haze, so they never flicker. `nearby` is the opacity of fences.
        void DrawBars(IDirect3DDevice9* device, const Scene& scene, const std::vector<bool>& buried, const Camera& camera,
                      const Look& look, float nearby, Renderer::Stats& stats)
        {
            device->SetFVF(kBarFormat);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE); // with the opacity of the layer
            device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
            device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
            device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
            device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            for (std::size_t i = 0; i < scene.bars.size(); ++i)
            {
                const BarTile& tile = scene.bars[i];
                const bool isNearby = tile.header.isNearby != 0;
                const float opacity = isNearby ? nearby : 1.0f;
                if (buried[i] || opacity <= 0.0f || !InView(camera, tile.header.low, tile.header.high))
                {
                    continue;
                }
                SetShift(device, camera, look, isNearby ? kDetailShift : 0.4f);
                device->SetRenderState(D3DRS_TEXTUREFACTOR, OpacityFactor(opacity));
                device->SetStreamSource(0, tile.vertices.Get(), 0, sizeof(BarVertex));
                device->SetIndices(tile.indices.Get());
                for (const BarPart& part : tile.parts)
                {
                    const UINT triangles = part.indexCount / 3;
                    device->SetTexture(0, scene.patterns[part.pattern].Get());
                    device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, static_cast<INT>(part.firstVertex), 0,
                                                 part.vertexCount, part.firstIndex, triangles);
                    stats.triangles += triangles;
                    ++stats.drawCalls;
                }
            }
        }

        // The states that all layers share.
        void SetStates(IDirect3DDevice9* device, const Camera& camera)
        {
            constexpr D3DMATRIX kIdentity{{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
            const D3DMATRIX view = ToDirect3D(camera.view);
            device->SetTransform(D3DTS_WORLD, &kIdentity);
            device->SetTransform(D3DTS_VIEW, &view);
            device->SetVertexShader(nullptr);
            device->SetPixelShader(nullptr);
            device->SetFVF(kVertexFormat);

            constexpr std::pair<D3DRENDERSTATETYPE, DWORD> kStates[] = {
                {D3DRS_LIGHTING, FALSE},          {D3DRS_SHADEMODE, D3DSHADE_GOURAUD},
                {D3DRS_ZENABLE, D3DZB_TRUE},      {D3DRS_ZFUNC, D3DCMP_LESSEQUAL},
                {D3DRS_CULLMODE, D3DCULL_NONE},   {D3DRS_ALPHATESTENABLE, FALSE},
                {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
                {D3DRS_BLENDOP, D3DBLENDOP_ADD},  {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
                {D3DRS_FOGENABLE, FALSE},         {D3DRS_SPECULARENABLE, FALSE},
                {D3DRS_STENCILENABLE, FALSE},     {D3DRS_SCISSORTESTENABLE, FALSE},
                {D3DRS_STENCILREF, 1},            {D3DRS_STENCILMASK, 0xFF},
                {D3DRS_STENCILWRITEMASK, 0xFF},   {D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP},
                {D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP}, {D3DRS_TWOSIDEDSTENCILMODE, FALSE},
                {D3DRS_CLIPPING, TRUE},           {D3DRS_CLIPPLANEENABLE, 0},
                {D3DRS_FILLMODE, D3DFILL_SOLID},  {D3DRS_COLORWRITEENABLE, 0x0F},
                {D3DRS_SRGBWRITEENABLE, FALSE},   {D3DRS_DEPTHBIAS, 0},
                {D3DRS_SLOPESCALEDEPTHBIAS, 0},   {D3DRS_VERTEXBLEND, D3DVBF_DISABLE},
                {D3DRS_INDEXEDVERTEXBLENDENABLE, FALSE}, {D3DRS_WRAP0, 0}, {D3DRS_WRAP1, 0},
                {D3DRS_MULTISAMPLEANTIALIAS, TRUE},      {D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF},
            };
            for (const auto& [state, value] : kStates)
            {
                device->SetRenderState(state, value);
            }

            // The light stays sharp in the tilted view.
            D3DCAPS9 caps{};
            device->GetDeviceCaps(&caps);
            const bool anisotropic = (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC) != 0;
            const std::pair<D3DSAMPLERSTATETYPE, DWORD> samplerStates[] = {
                {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP},
                {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP},
                {D3DSAMP_MAGFILTER, D3DTEXF_LINEAR},
                {D3DSAMP_MINFILTER, anisotropic ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR},
                {D3DSAMP_MIPFILTER, D3DTEXF_LINEAR},
                {D3DSAMP_MAXANISOTROPY, std::clamp<DWORD>(caps.MaxAnisotropy, 1, 8)},
                {D3DSAMP_MIPMAPLODBIAS, 0},
                {D3DSAMP_MAXMIPLEVEL, 0},
                {D3DSAMP_SRGBTEXTURE, FALSE},
            };
            for (const auto& [state, value] : samplerStates)
            {
                device->SetSamplerState(0, state, value);
            }
            constexpr std::pair<D3DTEXTURESTAGESTATETYPE, DWORD> kStageStates[] = {
                {D3DTSS_COLORARG1, D3DTA_DIFFUSE}, {D3DTSS_COLORARG2, D3DTA_TEXTURE},
                // Opacity: that of the vertices times that of the layer.
                {D3DTSS_ALPHAOP, D3DTOP_MODULATE}, {D3DTSS_ALPHAARG1, D3DTA_DIFFUSE},
                {D3DTSS_ALPHAARG2, D3DTA_TFACTOR}, {D3DTSS_RESULTARG, D3DTA_CURRENT},
            };
            for (const auto& [state, value] : kStageStates)
            {
                device->SetTextureStageState(0, state, value);
            }
            PlaceFromAbove(device, camera, 0, kLightSide);
        }

        // The band of a line: how far each of its edges is from the middle, in pixels, and how opaque it is there.
        struct Edge
        {
            float offset;
            float opacity;
        };
        constexpr std::size_t kBandEdges = 6;

        // A line faces the camera, so it is equally wide everywhere on the screen. Every point gives a row of
        // vertices, one for each edge.
        void MakeBand(const Line& line, const Camera& camera, float pixelsPerRadian, float scale,
                      std::vector<Vertex>& vertices, std::vector<std::uint16_t>& indices)
        {
            constexpr float kGlowOpacity = 0.32f;
            const float half = line.width * 0.5f * scale;
            const float glow = std::max(line.glow * scale, 0.5f);
            const float dim = line.glow > 0.0f ? kGlowOpacity : 0.0f;
            const std::array<Edge, kBandEdges> edges{{{-half - glow, 0.0f}, {-half - 0.5f, dim}, {-half + 0.5f, 1.0f},
                                                      {half - 0.5f, 1.0f}, {half + 0.5f, dim}, {half + glow, 0.0f}}};
            std::array<std::uint32_t, kBandEdges> colors{};
            const auto setColors = [&](float opacity)
            {
                for (std::size_t i = 0; i < edges.size(); ++i)
                {
                    const auto alpha =
                        static_cast<std::uint32_t>(static_cast<float>(line.color >> 24) * edges[i].opacity * opacity);
                    colors[i] = (line.color & 0x00FFFFFF) | (alpha << 24);
                }
            };
            setColors(1.0f);

            // Where the points are on the screen, in pixels from its middle. Points that are closer to each other than
            // a pixel or two add nothing.
            struct Seen
            {
                const Vector* place;
                float x, y;
                float depth;
                float along; // meters from the first point
            };
            static std::vector<Seen> seen;
            seen.clear();
            const float nearest = camera.distance * 0.05f;
            float passed = 0.0f;
            for (std::size_t i = 0; i < line.points.size(); ++i)
            {
                const Vector& p = line.points[i];
                if (i > 0)
                {
                    const Vector& before = line.points[i - 1];
                    passed += std::hypot(p.x - before.x, p.y - before.y, p.z - before.z);
                }
                const Vector way{p.x - camera.eye.x, p.y - camera.eye.y, p.z - camera.eye.z};
                const auto along = [&way](const Vector& axis) { return way.x * axis.x + way.y * axis.y + way.z * axis.z; };
                const float depth = std::max(along(camera.forward), nearest);
                const Seen point{&p, along(camera.right) / depth * pixelsPerRadian,
                                 along(camera.up) / depth * pixelsPerRadian, depth, passed};
                const bool last = !line.closed && i + 1 == line.points.size();
                if (seen.empty() || last || std::hypot(point.x - seen.back().x, point.y - seen.back().y) > 1.5f)
                {
                    seen.push_back(point);
                }
            }
            const std::size_t count = seen.size();
            const std::size_t rows = line.closed ? count + 1 : count;
            if (count < 2 || vertices.size() + rows * edges.size() > 0xFFFF)
            {
                return;
            }

            const std::size_t first = vertices.size();
            for (std::size_t row = 0; row < rows; ++row)
            {
                const std::size_t i = row % count;
                const Seen& here = seen[i];
                const Seen& before = line.closed ? seen[(i + count - 1) % count] : seen[i > 0 ? i - 1 : 0];
                const Seen& after = line.closed ? seen[(i + 1) % count] : seen[std::min(i + 1, count - 1)];
                // Across the line: the middle between its two directions here. At a corner the band has to reach
                // farther to stay as wide.
                const auto across = [](const Seen& from, const Seen& to)
                {
                    const float x = to.x - from.x;
                    const float y = to.y - from.y;
                    const float length = std::max(std::hypot(x, y), 0.001f);
                    return std::array{-y / length, x / length};
                };
                const std::array<float, 2> second = across(&here == &after ? before : here, &here == &after ? here : after);
                const std::array<float, 2> one = &before == &here ? second : across(before, here);
                std::array<float, 2> way{one[0] + second[0], one[1] + second[1]};
                const float length = std::max(std::hypot(way[0], way[1]), 0.001f);
                way = {way[0] / length, way[1] / length};
                const float stretch = 1.0f / std::max(way[0] * second[0] + way[1] * second[1], 0.4f);
                const float meters = here.depth / pixelsPerRadian * stretch; // for one pixel
                if (line.fadeIn > 0.0f)
                {
                    setColors(std::min(here.along / line.fadeIn, 1.0f));
                }
                for (std::size_t j = 0; j < edges.size(); ++j)
                {
                    const float x = way[0] * edges[j].offset * meters;
                    const float y = way[1] * edges[j].offset * meters;
                    vertices.push_back({here.place->x + camera.right.x * x + camera.up.x * y,
                                        here.place->y + camera.right.y * x + camera.up.y * y,
                                        here.place->z + camera.right.z * x + camera.up.z * y, colors[j]});
                }
                if (row == 0)
                {
                    continue;
                }
                for (std::size_t j = 0; j + 1 < edges.size(); ++j)
                {
                    const auto a = static_cast<std::uint16_t>(first + (row - 1) * edges.size() + j);
                    const auto b = static_cast<std::uint16_t>(a + 1);
                    const auto c = static_cast<std::uint16_t>(a + edges.size());
                    const auto d = static_cast<std::uint16_t>(c + 1);
                    indices.insert(indices.end(), {a, b, d, a, d, c});
                }
            }
        }

        // Lines lie on top of roads. What is behind a building shines through it, so a line is never lost.
        void DrawLines(IDirect3DDevice9* device, const Camera& camera, const Look& look, const std::vector<Line>& lines,
                       Renderer::Stats& stats)
        {
            D3DVIEWPORT9 viewport{};
            if (lines.empty() || FAILED(device->GetViewport(&viewport)))
            {
                return;
            }
            const float height = static_cast<float>(viewport.Height);
            const float pixelsPerRadian = height * 0.5f / std::tan(kFieldOfView * 0.5f);

            device->SetFVF(kVertexFormat);
            device->SetTexture(0, nullptr);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
            device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            SetShift(device, camera, look, 6.0f);
            static std::vector<Vertex> vertices;
            static std::vector<std::uint16_t> indices;
            vertices.clear();
            indices.clear();
            const int hidden = look.buildings < 1.0f ? 150 : 90; // how opaque it is there, of 255
            const auto draw = [&](bool behind)
            {
                device->SetRenderState(D3DRS_ZFUNC, behind ? D3DCMP_GREATER : D3DCMP_LESSEQUAL);
                device->SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(behind ? hidden : 255, 0, 0, 0));
                const UINT triangles = static_cast<UINT>(indices.size() / 3);
                device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(vertices.size()), triangles,
                                               indices.data(), D3DFMT_INDEX16, vertices.data(), sizeof(Vertex));
                stats.triangles += triangles;
                ++stats.drawCalls;
            };
            const auto drawAll = [&]
            {
                if (!indices.empty())
                {
                    draw(true);
                    draw(false);
                }
                vertices.clear();
                indices.clear();
            };
            for (const Line& line : lines)
            {
                // Indices have 16 bits, so many lines need more than one call.
                constexpr std::size_t kMost = 0xFFFF;
                if (vertices.size() + (line.points.size() + 1) * kBandEdges > kMost)
                {
                    drawAll();
                }
                MakeBand(line, camera, pixelsPerRadian, look.lineScale, vertices, indices);
            }
            drawAll();
        }

        // The states for a picture that is shown pixel by pixel. Its corners decide how opaque it is.
        void SetPictureStates(IDirect3DDevice9* device, IDirect3DTexture9* picture)
        {
            constexpr std::pair<D3DRENDERSTATETYPE, DWORD> kStates[] = {
                {D3DRS_ZENABLE, D3DZB_FALSE},        {D3DRS_ZWRITEENABLE, FALSE},
                {D3DRS_SHADEMODE, D3DSHADE_GOURAUD}, {D3DRS_ALPHATESTENABLE, FALSE},
                {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
                {D3DRS_BLENDOP, D3DBLENDOP_ADD},     {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
                {D3DRS_CULLMODE, D3DCULL_NONE},      {D3DRS_FILLMODE, D3DFILL_SOLID},
                {D3DRS_FOGENABLE, FALSE},            {D3DRS_STENCILENABLE, FALSE},
                {D3DRS_SCISSORTESTENABLE, FALSE},    {D3DRS_CLIPPLANEENABLE, 0},
                {D3DRS_COLORWRITEENABLE, 0x0F},      {D3DRS_SRGBWRITEENABLE, FALSE},
                {D3DRS_WRAP0, 0},                    {D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF},
            };
            for (const auto& [state, value] : kStates)
            {
                device->SetRenderState(state, value);
            }
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            constexpr std::pair<D3DTEXTURESTAGESTATETYPE, DWORD> kStageStates[] = {
                {D3DTSS_COLOROP, D3DTOP_SELECTARG1}, {D3DTSS_COLORARG1, D3DTA_TEXTURE},
                {D3DTSS_ALPHAOP, D3DTOP_SELECTARG1}, {D3DTSS_ALPHAARG1, D3DTA_DIFFUSE},
                {D3DTSS_TEXCOORDINDEX, 0},           {D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE},
                {D3DTSS_RESULTARG, D3DTA_CURRENT},
            };
            for (const auto& [state, value] : kStageStates)
            {
                device->SetTextureStageState(0, state, value);
            }
            constexpr std::pair<D3DSAMPLERSTATETYPE, DWORD> kSamplerStates[] = {
                {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP},
                {D3DSAMP_MAGFILTER, D3DTEXF_POINT},    {D3DSAMP_MINFILTER, D3DTEXF_POINT},
                {D3DSAMP_MIPFILTER, D3DTEXF_NONE},     {D3DSAMP_SRGBTEXTURE, FALSE},
            };
            for (const auto& [state, value] : kSamplerStates)
            {
                device->SetSamplerState(0, state, value);
            }
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
            device->SetVertexShader(nullptr);
            device->SetPixelShader(nullptr);
            device->SetTexture(0, picture);
        }

        // Shows a picture of the same size as the window, with round corners and soft edges.
        void ShowWindow(IDirect3DDevice9* device, IDirect3DTexture9* picture, const Window& window)
        {
            struct Corner
            {
                float x, y, z, w;
                std::uint32_t color;
                float u, v;
            };
            const float width = static_cast<float>(window.width);
            const float height = static_cast<float>(window.height);
            const auto alpha = static_cast<std::uint32_t>(std::clamp(window.opacity, 0.0f, 1.0f) * 255.0f + 0.5f) << 24;
            const auto corner = [&](float x, float y, std::uint32_t color)
            { return Corner{window.left + x - 0.5f, window.top + y - 0.5f, 0.0f, 1.0f, color, x / width, y / height}; };

            // Around the window: every point half a pixel inside its edge and half a pixel outside of it, where the
            // picture has faded away.
            constexpr int kSteps = 12; // of a corner
            constexpr float kQuarter = 1.57079633f;
            const float radius = std::clamp(window.radius, 1.0f, std::min(width, height) * 0.5f);
            std::array<Corner, 4 * (kSteps + 1) + 2> inside; // the middle first, and the first point again at the end
            std::array<Corner, 2 * (4 * (kSteps + 1) + 1)> edge;
            inside[0] = corner(width * 0.5f, height * 0.5f, alpha);
            for (int i = 0; i < 4 * (kSteps + 1); ++i)
            {
                const int quarter = i / (kSteps + 1); // top right, bottom right, bottom left, top left
                const float angle = kQuarter * (static_cast<float>(quarter - 1) +
                                                static_cast<float>(i % (kSteps + 1)) / static_cast<float>(kSteps));
                const float middleX = quarter < 2 ? width - radius : radius;
                const float middleY = quarter == 1 || quarter == 2 ? height - radius : radius;
                const auto at = [&](float reach, std::uint32_t color)
                { return corner(middleX + std::cos(angle) * reach, middleY + std::sin(angle) * reach, color); };
                inside[static_cast<std::size_t>(i) + 1] = at(radius - 0.5f, alpha);
                edge[static_cast<std::size_t>(i) * 2] = inside[static_cast<std::size_t>(i) + 1];
                edge[static_cast<std::size_t>(i) * 2 + 1] = at(radius + 0.5f, 0);
            }
            inside.back() = inside[1];
            edge[edge.size() - 2] = edge[0];
            edge[edge.size() - 1] = edge[1];

            SetPictureStates(device, picture);
            device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
            device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, static_cast<UINT>(inside.size()) - 2, inside.data(), sizeof(Corner));
            device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, static_cast<UINT>(edge.size()) - 2, edge.data(), sizeof(Corner));
        }

        // Covers the whole target at one depth, and returns how many pixels of it are seen.
        std::optional<DWORD> CountSeen(IDirect3DDevice9* device, IDirect3DQuery9* query, float depth)
        {
            constexpr std::uint32_t kColor = 0xFF808080;
            const Vertex corners[] = {{-1.0f, -1.0f, depth, kColor}, {1.0f, -1.0f, depth, kColor},
                                      {-1.0f, 1.0f, depth, kColor}, {1.0f, 1.0f, depth, kColor}};
            query->Issue(D3DISSUE_BEGIN);
            device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, sizeof(Vertex));
            query->Issue(D3DISSUE_END);

            constexpr auto kLongest = std::chrono::milliseconds(200);
            const auto start = std::chrono::steady_clock::now();
            DWORD seen = 0;
            HRESULT result = S_FALSE;
            while ((result = query->GetData(&seen, sizeof(seen), D3DGETDATA_FLUSH)) == S_FALSE &&
                   std::chrono::steady_clock::now() - start < kLongest)
            {
            }
            return result == S_OK ? std::optional(seen) : std::nullopt;
        }

        // Mods with modern lighting can stand between the game and Direct3D and change what the map asks for: they give it
        // another depth buffer, or turn the comparison around. No call reports that, so this draws something near and then
        // something far behind it. Nothing of the second may be seen. The target and its depth buffer have to be set.
        bool DepthWorks(IDirect3DDevice9* device, const Camera& camera)
        {
            ComPtr<IDirect3DQuery9> query;
            if (FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &query)))
            {
                return true; // this video card can't count, so there is no reason to doubt
            }
            device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
            SetStates(device, camera);
            constexpr D3DMATRIX kIdentity{{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
            device->SetTransform(D3DTS_VIEW, &kIdentity);
            device->SetTransform(D3DTS_PROJECTION, &kIdentity);
            device->SetTexture(0, nullptr);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
            const std::optional<DWORD> nearOne = CountSeen(device, query.Get(), 0.25f);
            const std::optional<DWORD> farOne = CountSeen(device, query.Get(), 0.75f);
            return !nearOne || !farOne || (*nearOne > 0 && *farOne == 0);
        }

        // What the device made of the map's wishes. For the log.
        std::string DescribeDepth(IDirect3DDevice9* device)
        {
            ComPtr<IDirect3DSurface9> color;
            ComPtr<IDirect3DSurface9> depth;
            D3DSURFACE_DESC ofColor{};
            D3DSURFACE_DESC ofDepth{};
            DWORD function = 0;
            if (FAILED(device->GetRenderTarget(0, &color)) || FAILED(color->GetDesc(&ofColor)) ||
                FAILED(device->GetDepthStencilSurface(&depth)) || FAILED(depth->GetDesc(&ofDepth)) ||
                FAILED(device->GetRenderState(D3DRS_ZFUNC, &function)))
            {
                return "no depth buffer";
            }
            return std::format("samples: picture {}, depth {}; depth format {:#x}, comparison {}",
                               static_cast<int>(ofColor.MultiSampleType), static_cast<int>(ofDepth.MultiSampleType),
                               static_cast<std::uint32_t>(ofDepth.Format), function);
        }

        float ScreenHeight(IDirect3DDevice9* device)
        {
            D3DVIEWPORT9 viewport{};
            return SUCCEEDED(device->GetViewport(&viewport)) ? static_cast<float>(viewport.Height) : 1080.0f;
        }

        bool HasStencil(IDirect3DDevice9* device)
        {
            ComPtr<IDirect3DSurface9> depth;
            D3DSURFACE_DESC description{};
            return SUCCEEDED(device->GetDepthStencilSurface(&depth)) && SUCCEEDED(depth->GetDesc(&description)) &&
                   description.Format == D3DFMT_D24S8;
        }
    }

    void Renderer::GpuClock::Start(IDirect3DDevice9* device)
    {
        if (!disjoint && (FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT, &disjoint)) ||
                          FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &frequency)) ||
                          FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &begin)) ||
                          FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &end))))
        {
            disjoint.Reset();
            return;
        }
        if (waiting)
        {
            BOOL interrupted = FALSE;
            UINT64 ticks = 0;
            UINT64 from = 0;
            UINT64 to = 0;
            if (disjoint->GetData(&interrupted, sizeof(interrupted), 0) != S_OK ||
                frequency->GetData(&ticks, sizeof(ticks), 0) != S_OK ||
                begin->GetData(&from, sizeof(from), 0) != S_OK || end->GetData(&to, sizeof(to), 0) != S_OK)
            {
                return;
            }
            waiting = false;
            if (!interrupted && ticks > 0)
            {
                const float measured = static_cast<float>(static_cast<double>(to - from) * 1000.0 / ticks);
                milliseconds = milliseconds > 0.0f ? std::lerp(milliseconds, measured, 0.1f) : measured;
            }
        }
        disjoint->Issue(D3DISSUE_BEGIN);
        begin->Issue(D3DISSUE_END);
        running = true;
    }

    void Renderer::GpuClock::Stop()
    {
        if (running)
        {
            end->Issue(D3DISSUE_END);
            frequency->Issue(D3DISSUE_END);
            disjoint->Issue(D3DISSUE_END);
            running = false;
            waiting = true;
        }
    }

    void Renderer::ReleaseVideoMemory()
    {
        picture_.reset();
        gpu_ = {};
        gameStates_.Reset();
        cover_.Reset();
        buriedTiles_.clear(); // so that the next Draw() makes the cover again
    }

    void Renderer::LimitHeight(int pixels)
    {
        const UINT rows = static_cast<UINT>(std::max(pixels, 0));
        if (mostRows_ != rows)
        {
            mostRows_ = rows;
            mostSamples_ = 8; // what was too much for the old size may be fine for the new one
            picture_.reset();
            gpu_ = {};
        }
    }

    bool Renderer::PreparePicture(IDirect3DDevice9* device, D3DFORMAT format, UINT width, UINT height, bool reduced)
    {
        if (picture_ && picture_->width == width && picture_->height == height)
        {
            return true;
        }
        picture_.reset();
        if (pictureFailed_)
        {
            return false;
        }
        const int most = reduced ? std::min(mostSamples_, kMostSamplesOfReduced) : mostSamples_;
        for (int samples = most; samples >= 1; samples /= 2)
        {
            Picture picture;
            picture.width = width;
            picture.height = height;
            picture.samples = samples;
            const auto type = samples > 1 ? static_cast<D3DMULTISAMPLE_TYPE>(samples) : D3DMULTISAMPLE_NONE;
            if (SUCCEEDED(device->CreateRenderTarget(width, height, format, type, 0, FALSE, &picture.color, nullptr)) &&
                SUCCEEDED(device->CreateDepthStencilSurface(width, height, D3DFMT_D24S8, type, 0, TRUE, &picture.depth,
                                                            nullptr)) &&
                SUCCEEDED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT,
                                                &picture.result, nullptr)))
            {
                log::Info("{}: drawn at {}x{}, {} samples for a pixel", name_, width, height, samples);
                picture_ = std::move(picture);
                return true;
            }
        }
        log::Warning("{}: no surface for the picture on this video card", name_);
        pictureFailed_ = true;
        return false;
    }

    // A slow video card gets fewer samples instead of fewer frames. Call before the map is drawn again.
    void Renderer::AdaptSmoothness()
    {
        const Clock::time_point now = Clock::now();
        const float passed = std::chrono::duration<float, std::milli>(now - lastDraw_).count();
        lastDraw_ = now;
        constexpr float kPause = 250.0f; // it stood still
        if (passed < kPause)
        {
            frameMilliseconds_ = frameMilliseconds_ > 0.0f ? std::lerp(frameMilliseconds_, passed, 0.1f) : passed;
        }
        if (now < nextCheck_)
        {
            return;
        }
        nextCheck_ = now + kCheckInterval;
        if (picture_ && picture_->samples > 2 && gpu_.milliseconds > kSlowGpuMilliseconds &&
            gpu_.milliseconds > frameMilliseconds_ * kSlowGpuShare)
        {
            log::Info("{}: {:.1f} ms on the video card with {} samples, trying fewer", name_, gpu_.milliseconds,
                      picture_->samples);
            mostSamples_ = picture_->samples / 2;
            picture_.reset();
            gpu_ = {};
        }
    }

    // Puts the cover into a texture when it has changed, and finds the tiles that it hides.
    void Renderer::PrepareCover(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay)
    {
        if (coverVersion_ == overlay.coverVersion && buriedTiles_.size() == scene.tiles.size())
        {
            return;
        }
        coverVersion_ = overlay.coverVersion;
        buriedTiles_.assign(scene.tiles.size(), false);
        buriedBars_.assign(scene.bars.size(), false);
        const Cover& cover = overlay.cover;
        const auto side = static_cast<UINT>(cover.side);
        if (cover.side <= 0 || cover.pixels.size() < static_cast<std::size_t>(side) * side)
        {
            cover_.Reset();
            return;
        }
        D3DSURFACE_DESC description{};
        if (!cover_ || FAILED(cover_->GetLevelDesc(0, &description)) || description.Width != side)
        {
            cover_.Reset();
            if (FAILED(device->CreateTexture(side, side, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &cover_, nullptr)))
            {
                log::Warning("Map: no memory for a cover of {}x{}", side, side);
                return;
            }
        }
        D3DLOCKED_RECT locked{};
        if (FAILED(cover_->LockRect(0, &locked, nullptr, 0)))
        {
            cover_.Reset();
            return;
        }
        for (UINT row = 0; row < side; ++row)
        {
            std::memcpy(static_cast<char*>(locked.pBits) + static_cast<std::ptrdiff_t>(row) * locked.Pitch,
                        cover.pixels.data() + static_cast<std::size_t>(row) * side, side * sizeof(std::uint32_t));
        }
        cover_->UnlockRect(0);

        // A tile is hidden if the cover is dense everywhere above it.
        constexpr std::uint32_t kDense = 0xE0;
        const float pixelsPerMeter = static_cast<float>(side) / kCoverSide;
        const auto pixel = [&](float meters)
        {
            const float at = (meters + kCoverSide * 0.5f) * pixelsPerMeter;
            return static_cast<UINT>(std::clamp(at, 0.0f, static_cast<float>(side - 1)));
        };
        const auto isBuried = [&](const float (&low)[3], const float (&high)[3])
        {
            for (UINT y = pixel(low[1]); y <= pixel(high[1]); ++y)
            {
                const std::uint32_t* row = cover.pixels.data() + static_cast<std::size_t>(y) * side;
                if (!std::all_of(row + pixel(low[0]), row + pixel(high[0]) + 1,
                                 [](std::uint32_t color) { return color >> 24 >= kDense; }))
                {
                    return false;
                }
            }
            return true;
        };
        for (std::size_t i = 0; i < scene.tiles.size(); ++i)
        {
            buriedTiles_[i] = isBuried(scene.tiles[i].header.low, scene.tiles[i].header.high);
        }
        for (std::size_t i = 0; i < scene.bars.size(); ++i)
        {
            buriedBars_[i] = isBuried(scene.bars[i].header.low, scene.bars[i].header.high);
        }
    }

    // Direct3D itself, without the mods that stand before it: what it has made knows no other device.
    ComPtr<IDirect3DDevice9> Renderer::Direct3D() const
    {
        ComPtr<IDirect3DDevice9> device;
        gameStates_->GetDevice(&device);
        return device;
    }

    // Tries the depth buffer of the picture once. Returns false if the map has to be drawn past the other mods.
    bool Renderer::CheckDepth(IDirect3DDevice9* device, const Camera& camera)
    {
        if (DepthWorks(device, camera))
        {
            depthChecked_ = true;
            return true;
        }
        const ComPtr<IDirect3DDevice9> direct = Direct3D();
        if (!passesBy_ && direct && direct.Get() != device)
        {
            log::Info("{}: another mod changes the depth buffer ({}), so the map is drawn past it", name_,
                      DescribeDepth(device));
            passesBy_ = true;
            return false; // and the depth buffer is tried again there
        }
        log::Warning("{}: the depth buffer doesn't work ({}), so the land covers the buildings", name_,
                     DescribeDepth(device));
        depthChecked_ = true;
        return true;
    }

    // Draws the map into the picture if something has changed, and shows the picture. Returns false if that doesn't
    // work on this video card.
    bool Renderer::DrawPicture(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                               const Window* window)
    {
        const Content content{camera.combined, overlay.linesVersion, overlay.coverVersion,
                              window ? window->plain : std::nullopt};
        if (picture_ && picture_->content != content)
        {
            AdaptSmoothness();
        }
        ComPtr<IDirect3DSurface9> screen;
        D3DSURFACE_DESC description{};
        D3DVIEWPORT9 viewport{};
        if (FAILED(device->GetRenderTarget(0, &screen)) || FAILED(screen->GetDesc(&description)) ||
            FAILED(device->GetViewport(&viewport)))
        {
            return false;
        }
        const bool reduced = !window && mostRows_ > 0 && mostRows_ < description.Height;
        UINT width = description.Width;
        UINT height = description.Height;
        if (window)
        {
            width = static_cast<UINT>(window->width);
            height = static_cast<UINT>(window->height);
        }
        else if (reduced)
        {
            height = mostRows_;
            width = std::max(description.Width * height / description.Height, 1u);
        }
        if (width == 0 || height == 0 || !PreparePicture(device, description.Format, width, height, reduced))
        {
            return false;
        }
        // A reduced map still fills the screen, so it shows as much as one with all pixels.
        const float smaller = window ? static_cast<float>(description.Height) / static_cast<float>(height) : 1.0f;
        const Look look{.distance = camera.distance * smaller,
                        .lineScale = window ? window->lineScale : static_cast<float>(height) / 1080.0f,
                        .buildings = window ? window->buildings : 1.0f,
                        .plain = content.plain};

        if (picture_->content != content)
        {
            ComPtr<IDirect3DSurface9> screenDepth;
            device->GetDepthStencilSurface(&screenDepth);
            // Setting a target also resets the viewport to the whole surface.
            device->SetRenderTarget(0, picture_->color.Get());
            device->SetDepthStencilSurface(picture_->depth.Get());
            const bool passBy = !depthChecked_ && !CheckDepth(device, camera);
            if (!passBy)
            {
                DrawScene(device, scene, overlay, camera, look);
            }
            device->SetRenderTarget(0, screen.Get());
            device->SetDepthStencilSurface(screenDepth.Get());
            device->SetViewport(&viewport);
            if (passBy)
            {
                picture_.reset(); // Direct3D itself makes another one
                return DrawPicture(Direct3D().Get(), scene, overlay, camera, window);
            }

            ComPtr<IDirect3DSurface9> result;
            if (FAILED(picture_->result->GetSurfaceLevel(0, &result)) ||
                FAILED(device->StretchRect(picture_->color.Get(), nullptr, result.Get(), nullptr, D3DTEXF_NONE)))
            {
                log::Warning("{}: the picture couldn't be copied", name_);
                pictureFailed_ = true;
                picture_.reset();
                return false;
            }
            picture_->content = content;
        }
        if (window)
        {
            ShowWindow(device, picture_->result.Get(), *window);
        }
        else
        {
            render::ShowPicture(device, picture_->result.Get(), static_cast<float>(description.Width),
                                static_cast<float>(description.Height), reduced);
        }
        return true;
    }

    void Renderer::DrawScene(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                             const Look& look)
    {
        gpu_.Start(device);
        const bool stencil = HasStencil(device);
        device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | (stencil ? D3DCLEAR_STENCIL : 0),
                      look.plain ? 0xFF000000 | look.plain->water : scene.waterColor, 1.0f, 0);
        SetStates(device, camera);
        SetCover(device, camera, look.plain ? nullptr : cover_.Get());

        std::array<std::vector<const Tile*>, static_cast<std::size_t>(Detail::Count)> visible;
        std::array<std::vector<const Tile*>, static_cast<std::size_t>(Detail::Count)> clear; // not under the cover
        for (std::size_t i = 0; i < scene.tiles.size(); ++i)
        {
            const Tile& tile = scene.tiles[i];
            if (InView(camera, tile.header.low, tile.header.high))
            {
                visible[static_cast<std::size_t>(tile.header.detail)].push_back(&tile);
                if (!buriedTiles_[i])
                {
                    clear[static_cast<std::size_t>(tile.header.detail)].push_back(&tile);
                }
            }
        }

        // Thin things break up into flickering dots when they get narrower than a pixel, so each of them
        // fades out before that. From high above wide roads without edges take over.
        const auto fadeOut = [&look](float from, float to)
        { return std::clamp((to - look.distance) / (to - from), 0.0f, 1.0f); };
        const float thin = fadeOut(800.0f, 1800.0f);
        const float lines = fadeOut(500.0f, 800.0f);
        const float stripes = fadeOut(1600.0f, 2800.0f);
        const float wide = 1.0f - fadeOut(3200.0f, 4000.0f);
        const float narrow = wide < 1.0f ? 1.0f : 0.0f;
        const float nearby = fadeOut(850.0f, 1350.0f); // garden walls, posts and fences
        // A road behind the edge of a hill or in a cutting shines through the land, as long as no more than
        // this many meters of it are in the way. Its line stays whole from every side.
        constexpr float kHillShift = 16.0f;
        const float hidden = stencil ? 0.4f * narrow : 0.0f;
        constexpr float kSimpleFrom = 1500.0f;
        constexpr float kFarFrom = 3600.0f;
        const Detail detail = look.distance > kFarFrom      ? Detail::Far
                              : look.distance > kSimpleFrom ? Detail::Simple
                                                            : Detail::Full;
        const bool seeThrough = look.buildings < 1.0f;
        stats_ = {};
        const Area onLand = stencil ? Area::Land : Area::Everywhere;
        if (look.plain)
        {
            // No building hides a road here, and neither does a hill.
            const PlainColors& plain = *look.plain;
            const float whole = stencil ? narrow : 0.0f;
            const Pass passes[] = {
                {.layer = Layer::Decks, .detail = detail, .color = plain.land},
                {.layer = Layer::Ground, .detail = detail, .area = onLand, .color = plain.land},
                {.layer = Layer::Cliffs, .detail = detail, .area = onLand, .color = plain.land},
                {.layer = Layer::Water, .detail = detail, .color = plain.water},
                {.layer = Layer::Sea, .detail = Detail::Simple, .color = plain.water},
                {.layer = Layer::Roads, .shift = kHillShift, .opacity = whole, .depth = Depth::Test, .area = Area::OnLand,
                 .color = plain.road},
                {.layer = Layer::Highways, .shift = kHillShift, .opacity = whole, .depth = Depth::Test,
                 .area = Area::OnLand, .color = plain.highway},
                {.layer = Layer::Tracks, .shift = 0.7f, .opacity = thin, .color = plain.track},
                {.layer = Layer::HighwayEdges, .shift = 0.8f, .opacity = thin, .color = plain.highwayEdge},
                {.layer = Layer::Roads, .shift = 1.1f, .opacity = narrow, .color = plain.road},
                {.layer = Layer::Highways, .shift = 1.4f, .opacity = narrow, .color = plain.highway},
                {.layer = Layer::FarRoads, .detail = Detail::Far, .shift = 1.2f, .opacity = wide, .color = plain.road},
                {.layer = Layer::FarHighways, .detail = Detail::Far, .shift = 1.5f, .opacity = wide, .color = plain.highway},
                {.layer = Layer::Tunnels, .shift = 1.5f, .opacity = thin, .depth = Depth::Test, .color = plain.road},
            };
            for (const Pass& pass : passes)
            {
                if (pass.opacity > 0.0f)
                {
                    DrawLayer(device, scene, camera, look, pass, visible[static_cast<std::size_t>(pass.detail)], stats_);
                }
            }
            device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
            DrawLines(device, camera, look, overlay.lines, stats_);
            gpu_.Stop();
            return;
        }

        // Tall things first: what they hide is then skipped by the video card. Edges before roads: where roads
        // meet, the road of one covers the edge of the other. Things with holes last.
        const Pass passes[] = {
            {.layer = Layer::Buildings, .detail = detail, .opacity = seeThrough ? 0.0f : 1.0f},
            {.layer = Layer::Decks, .detail = detail, .lit = true},
            {.layer = Layer::Ground, .detail = detail, .lit = true, .area = onLand},
            // The light lies over the map from above, so it would be smeared down a steep face.
            {.layer = Layer::Cliffs, .detail = detail, .area = onLand},
            {.layer = Layer::Water, .detail = detail, .lit = true},
            {.layer = Layer::Sea, .detail = Detail::Simple, .lit = true},
            {.layer = Layer::Roads, .lit = true, .shift = kHillShift, .opacity = hidden, .depth = Depth::Test,
             .area = Area::OnLand},
            {.layer = Layer::Highways, .lit = true, .shift = kHillShift, .opacity = hidden, .depth = Depth::Test,
             .area = Area::OnLand},
            {.layer = Layer::Tracks, .lit = true, .shift = 0.7f, .opacity = thin},
            {.layer = Layer::HighwayEdges, .lit = true, .shift = 0.8f, .opacity = thin},
            {.layer = Layer::Roads, .lit = true, .shift = 1.1f, .opacity = narrow},
            {.layer = Layer::Highways, .lit = true, .shift = 1.4f, .opacity = narrow},
            {.layer = Layer::Stripes, .lit = true, .shift = 2.8f, .opacity = stripes, .depth = Depth::Test},
            {.layer = Layer::Lines, .lit = true, .shift = 3.0f, .opacity = lines, .depth = Depth::Test},
            {.layer = Layer::FarRoads, .detail = Detail::Far, .lit = true, .shift = 1.2f, .opacity = wide},
            {.layer = Layer::FarHighways, .detail = Detail::Far, .lit = true, .shift = 1.5f, .opacity = wide},
            {.layer = Layer::Tunnels, .lit = true, .shift = 1.5f, .opacity = thin, .depth = Depth::Test},
            {.layer = Layer::Details, .shift = kDetailShift, .opacity = nearby},
        };
        for (const Pass& pass : passes)
        {
            if (pass.opacity > 0.0f)
            {
                // Under a dense cover only the shape of the land can still be seen.
                const bool land = pass.layer == Layer::Ground || pass.layer == Layer::Cliffs || pass.layer == Layer::Water ||
                                  pass.layer == Layer::Sea;
                const auto& tiles = land ? visible : clear;
                DrawLayer(device, scene, camera, look, pass, tiles[static_cast<std::size_t>(pass.detail)], stats_);
            }
        }
        if (seeThrough)
        {
            // First only how far they are, so that nobody sees one wall of a building through another.
            const auto& tiles = clear[static_cast<std::size_t>(detail)];
            device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
            DrawLayer(device, scene, camera, look, {.layer = Layer::Buildings, .detail = detail}, tiles, stats_);
            device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x0F);
            DrawLayer(device, scene, camera, look,
                      {.layer = Layer::Buildings, .detail = detail, .opacity = look.buildings, .depth = Depth::Test}, tiles,
                      stats_);
        }
        if (cover_)
        {
            DrawBackground(device, scene, camera, look, stats_);
        }
        DrawBars(device, scene, buriedBars_, camera, look, nearby, stats_);
        SetCover(device, camera, nullptr);
        DrawLines(device, camera, look, overlay.lines, stats_);
        gpu_.Stop();
    }

    void Renderer::Draw(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera)
    {
        DrawOn(device, scene, overlay, camera, nullptr);
    }

    bool Renderer::DrawWindow(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                              const Window& window)
    {
        return DrawOn(device, scene, overlay, camera, &window);
    }

    bool Renderer::DrawOn(IDirect3DDevice9* device, const Scene& scene, const Overlay& overlay, const Camera& camera,
                          const Window* window)
    {
        // Remembers every state of the device and puts it back, so RenderWare's own record stays true. Making the
        // record takes long, filling it again does not, so one is enough for all frames.
        if (FAILED(gameStates_ ? gameStates_->Capture() : device->CreateStateBlock(D3DSBT_ALL, &gameStates_)))
        {
            return false;
        }
        const ComPtr<IDirect3DDevice9> direct = passesBy_ ? Direct3D() : nullptr;
        if (direct)
        {
            device = direct.Get();
        }
        PrepareCover(device, scene, overlay);
        const bool drawn = DrawPicture(device, scene, overlay, camera, window);
        if (!drawn && !window)
        {
            DrawScene(device, scene, overlay, camera,
                      {.distance = camera.distance, .lineScale = ScreenHeight(device) / 1080.0f});
        }
        gameStates_->Apply();
        return drawn;
    }
}
