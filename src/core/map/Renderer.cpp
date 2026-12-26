#include "core/map/Renderer.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "core/Log.h"

namespace parallax::map
{
    namespace
    {
        // Half of the samples must do when the video card needs more time than this.
        constexpr float kSlowGpuMilliseconds = 5.0f;
        constexpr auto kCheckInterval = std::chrono::seconds(2);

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
        };

        // Roads lie almost exactly on the ground, so the depth buffer can't tell which one is on top. A layer
        // with a shift is drawn in its place but compared as if it were nearer. The shift stays below the height
        // of a bridge, or the road under it would show through.
        void SetShift(IDirect3DDevice9* device, const Camera& camera, float shift)
        {
            // The simplified ground of the far view follows the real one less exactly.
            const float meters = shift * std::min(1.0f + camera.distance / 1500.0f, 2.4f);
            D3DMATRIX projection = ToDirect3D(camera.projection);
            projection.m[3][2] *= 1.0f + meters / camera.distance;
            device->SetTransform(D3DTS_PROJECTION, &projection);
        }

        // The light lies over the map from above: placed by the world position instead of coordinates in the
        // vertices. Direct3D gives the position as the camera sees it, so the matrix undoes the view first.
        void PlaceLight(IDirect3DDevice9* device, const Camera& camera)
        {
            constexpr float kScale = 1.0f / kLightSide;
            const Vector& r = camera.right;
            const Vector& u = camera.up;
            const Vector& f = camera.forward;
            const D3DMATRIX place{{{
                r.x * kScale, r.y * kScale, 0.0f, 0.0f,
                u.x * kScale, u.y * kScale, 0.0f, 0.0f,
                f.x * kScale, f.y * kScale, 0.0f, 0.0f,
                camera.eye.x * kScale + 0.5f, camera.eye.y * kScale + 0.5f, 0.0f, 1.0f,
            }}};
            device->SetTransform(D3DTS_TEXTURE0, &place);
            device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
            device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
        }

        // The color of a layer comes from its corners. On flat things the light changes it.
        void SetSurface(IDirect3DDevice9* device, const Scene& scene, const Pass& pass)
        {
            device->SetTexture(0, pass.lit ? scene.light.Get() : nullptr);
            // A half in the light map leaves the color as it is, more is brighter.
            device->SetTextureStageState(0, D3DTSS_COLOROP, pass.lit ? D3DTOP_MODULATE2X : D3DTOP_SELECTARG1);

            const bool transparent = pass.opacity < 1.0f || pass.layer == Layer::Tunnels;
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, transparent);
            device->SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(static_cast<int>(pass.opacity * 255.0f), 0, 0, 0));
            device->SetRenderState(D3DRS_ZWRITEENABLE, pass.depth == Depth::Write);

            device->SetRenderState(D3DRS_STENCILENABLE, pass.area != Area::Everywhere);
            const bool marks = pass.area == Area::Land;
            device->SetRenderState(D3DRS_STENCILFUNC, marks ? D3DCMP_ALWAYS : D3DCMP_EQUAL);
            device->SetRenderState(D3DRS_STENCILPASS, marks ? D3DSTENCILOP_REPLACE : D3DSTENCILOP_INCRSAT);
        }

        void DrawLayer(IDirect3DDevice9* device, const Scene& scene, const Camera& camera, const Pass& pass,
                       std::span<const Tile* const> tiles, Renderer::Stats& stats)
        {
            SetSurface(device, scene, pass);
            SetShift(device, camera, pass.shift);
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

        // The sheets of bars take their holes from a picture. Far away the bars of its smaller levels melt into an
        // even haze, so they never flicker.
        void DrawBars(IDirect3DDevice9* device, const Scene& scene, const Camera& camera, Renderer::Stats& stats)
        {
            device->SetFVF(kBarFormat);
            device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
            device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
            device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
            device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
            device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            SetShift(device, camera, 0.4f);
            for (const BarTile& tile : scene.bars)
            {
                if (!InView(camera, tile.header.low, tile.header.high))
                {
                    continue;
                }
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
            device->SetTexture(1, nullptr);
            device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
            device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
            PlaceLight(device, camera);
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
        smooth_.reset();
        gpu_ = {};
        gameStates_.Reset();
    }

    bool Renderer::PrepareSmoothTarget(IDirect3DDevice9* device, const D3DSURFACE_DESC& screen)
    {
        if (smooth_ && smooth_->width == screen.Width && smooth_->height == screen.Height)
        {
            return true;
        }
        // With the game's own anti-aliasing on, the screen is smooth already.
        if (smoothFailed_ || screen.MultiSampleType != D3DMULTISAMPLE_NONE)
        {
            return false;
        }
        for (int samples = mostSamples_; samples >= 2; samples /= 2)
        {
            SmoothTarget target;
            target.width = screen.Width;
            target.height = screen.Height;
            target.samples = samples;
            const auto type = static_cast<D3DMULTISAMPLE_TYPE>(samples);
            if (SUCCEEDED(device->CreateRenderTarget(screen.Width, screen.Height, screen.Format, type, 0, FALSE,
                                                     &target.color, nullptr)) &&
                SUCCEEDED(device->CreateDepthStencilSurface(screen.Width, screen.Height, D3DFMT_D24S8, type, 0,
                                                            TRUE, &target.depth, nullptr)))
            {
                log::Info("Map: smooth edges with {} samples", samples);
                smooth_ = std::move(target);
                return true;
            }
        }
        log::Warning("Map: no smooth edges on this video card");
        smoothFailed_ = true;
        return false;
    }

    // A slow video card gets fewer samples instead of fewer frames.
    void Renderer::AdaptSmoothness()
    {
        const Clock::time_point now = Clock::now();
        if (now < nextCheck_)
        {
            return;
        }
        nextCheck_ = now + kCheckInterval;
        if (smooth_ && smooth_->samples > 2 && gpu_.milliseconds > kSlowGpuMilliseconds)
        {
            log::Info("Map: {:.1f} ms on the video card with {} samples, trying fewer",
                      gpu_.milliseconds, smooth_->samples);
            mostSamples_ = smooth_->samples / 2;
            ReleaseVideoMemory();
        }
    }

    void Renderer::DrawSmoothScene(IDirect3DDevice9* device, const Scene& scene, const Camera& camera)
    {
        ComPtr<IDirect3DSurface9> screen;
        ComPtr<IDirect3DSurface9> screenDepth;
        D3DSURFACE_DESC description{};
        D3DVIEWPORT9 viewport{};
        if (FAILED(device->GetRenderTarget(0, &screen)) || FAILED(screen->GetDesc(&description)) ||
            FAILED(device->GetViewport(&viewport)) || !PrepareSmoothTarget(device, description))
        {
            DrawScene(device, scene, camera);
            return;
        }
        device->GetDepthStencilSurface(&screenDepth);

        if (smooth_->shown != camera.combined)
        {
            // Setting a target also resets the viewport to the whole surface.
            device->SetRenderTarget(0, smooth_->color.Get());
            device->SetDepthStencilSurface(smooth_->depth.Get());
            DrawScene(device, scene, camera);
            device->SetRenderTarget(0, screen.Get());
            device->SetDepthStencilSurface(screenDepth.Get());
            device->SetViewport(&viewport);
            smooth_->shown = camera.combined;
        }
        if (FAILED(device->StretchRect(smooth_->color.Get(), nullptr, screen.Get(), nullptr, D3DTEXF_NONE)))
        {
            log::Warning("Map: the smooth picture couldn't be copied to the screen");
            smoothFailed_ = true;
            ReleaseVideoMemory();
            DrawScene(device, scene, camera);
        }
    }

    void Renderer::DrawScene(IDirect3DDevice9* device, const Scene& scene, const Camera& camera)
    {
        // Remembers every state of the device and puts it back, so RenderWare's own record stays true. Making the
        // record takes long, filling it again does not, so one is enough for all frames.
        if (FAILED(gameStates_ ? gameStates_->Capture() : device->CreateStateBlock(D3DSBT_ALL, &gameStates_)))
        {
            return;
        }
        const bool stencil = HasStencil(device);
        device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | (stencil ? D3DCLEAR_STENCIL : 0),
                      scene.waterColor, 1.0f, 0);
        SetStates(device, camera);

        std::array<std::vector<const Tile*>, static_cast<std::size_t>(Detail::Count)> visible;
        for (const Tile& tile : scene.tiles)
        {
            if (InView(camera, tile.header.low, tile.header.high))
            {
                visible[static_cast<std::size_t>(tile.header.detail)].push_back(&tile);
            }
        }

        // Thin things break up into flickering dots when they get narrower than a pixel, so each of them
        // fades out before that. From high above wide roads without edges take over.
        const auto fadeOut = [&camera](float from, float to)
        { return std::clamp((to - camera.distance) / (to - from), 0.0f, 1.0f); };
        const float thin = fadeOut(800.0f, 1800.0f);
        const float lines = fadeOut(500.0f, 800.0f);
        const float stripes = fadeOut(1600.0f, 2800.0f);
        const float wide = 1.0f - fadeOut(3200.0f, 4000.0f);
        const float narrow = wide < 1.0f ? 1.0f : 0.0f;
        // A road behind the edge of a hill or in a cutting shines through the land, as long as no more than
        // this many meters of it are in the way. Its line stays whole from every side.
        constexpr float kHillShift = 16.0f;
        const float hidden = stencil ? 0.4f * narrow : 0.0f;
        constexpr float kSimpleFrom = 1500.0f;
        constexpr float kFarFrom = 3600.0f;
        const Detail detail = camera.distance > kFarFrom      ? Detail::Far
                              : camera.distance > kSimpleFrom ? Detail::Simple
                                                              : Detail::Full;

        // Tall things first: what they hide is then skipped by the video card. Edges before roads: where roads
        // meet, the road of one covers the edge of the other. Things with holes last.
        const Pass passes[] = {
            {.layer = Layer::Buildings, .detail = detail},
            {.layer = Layer::Decks, .detail = detail, .lit = true},
            {.layer = Layer::Ground, .detail = detail, .lit = true,
             .area = stencil ? Area::Land : Area::Everywhere},
            // The light lies over the map from above, so it would be smeared down a steep face.
            {.layer = Layer::Cliffs, .detail = detail, .area = stencil ? Area::Land : Area::Everywhere},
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
        };
        stats_ = {};
        for (const Pass& pass : passes)
        {
            if (pass.opacity > 0.0f)
            {
                DrawLayer(device, scene, camera, pass, visible[static_cast<std::size_t>(pass.detail)], stats_);
            }
        }
        DrawBars(device, scene, camera, stats_);

        gameStates_->Apply();
    }

    void Renderer::Draw(IDirect3DDevice9* device, const Scene& scene, const Camera& camera)
    {
        gpu_.Start(device);
        DrawSmoothScene(device, scene, camera);
        gpu_.Stop();
        AdaptSmoothness();
    }
}
