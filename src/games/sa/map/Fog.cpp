#include "games/sa/map/Fog.h"

#include <plugin.h>
#include <CTheZones.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/map/Camera.h"
#include "core/map/Overlay.h"

namespace parallax::sa
{
    namespace
    {
        // As on the stock map: whoever has visited so many of the 100 squares sees the whole state.
        constexpr int kEnough = 80;
        constexpr int kSquares = 10; // on each side of the state
        constexpr float kSquare = 2.0f * map::kEdge / kSquares;

        // The sea around the state is as clear as the square next to it, but not without end.
        constexpr float kLastPlace = map::kEdge + 480.0f;

        // The grid of the fog covers the same square as the cover of the map.
        constexpr int kSide = 512;
        constexpr float kCell = map::kCoverSide / kSide;
        constexpr float kHalf = map::kCoverSide * 0.5f;

        // The squares of the game are bent: the corners of another net move at random, and everything between them moves
        // along. What was a square becomes a shape with many sides.
        constexpr float kNet = 310.0f;
        constexpr float kBend = 110.0f;
        constexpr int kNetSide = static_cast<int>(map::kCoverSide / kNet) + 2;

        // How far the edges are blurred, in cells of the grid.
        constexpr int kBlur = 2;

        struct Shift
        {
            float x = 0.0f;
            float y = 0.0f;
        };

        // From -1 to 1, and always the same for the same number: the fog must not change its shape.
        float Random(std::uint32_t number)
        {
            number = (number ^ (number >> 15)) * 0x2C1B3C6Du;
            number = (number ^ (number >> 12)) * 0x297A2D39u;
            number ^= number >> 15;
            return static_cast<float>(number & 0xFFFF) / 32767.5f - 1.0f;
        }

        // How the corners of the net have moved.
        std::array<Shift, kNetSide * kNetSide> MakeNet()
        {
            std::array<Shift, kNetSide * kNetSide> net;
            for (std::uint32_t i = 0; i < net.size(); ++i)
            {
                net[i] = {Random(2 * i + 1) * kBend, Random(2 * i + 2) * kBend};
            }
            return net;
        }

        // Every mesh of the net is two triangles. Inside of a triangle straight lines stay straight.
        Shift ShiftAt(const std::array<Shift, kNetSide * kNetSide>& net, float x, float y)
        {
            const float column = (x + kHalf) / kNet;
            const float row = (y + kHalf) / kNet;
            const int left = static_cast<int>(column);
            const int low = static_cast<int>(row);
            const float right = column - static_cast<float>(left);
            const float up = row - static_cast<float>(low);
            const Shift* corner = net.data() + low * kNetSide + left;
            const Shift& start = corner[0];
            const Shift& end = corner[kNetSide + 1];
            const Shift& side = right > up ? corner[1] : corner[kNetSide];
            const float toStart = 1.0f - std::max(right, up);
            const float toEnd = std::min(right, up);
            const float toSide = 1.0f - toStart - toEnd;
            return {start.x * toStart + end.x * toEnd + side.x * toSide, start.y * toStart + end.y * toEnd + side.y * toSide};
        }

        // Gives every cell the average of itself and its neighbors in the row, and turns the grid: its rows become the
        // columns of the result. Twice, and it is blurred in both directions.
        void BlurAndTurn(const std::vector<float>& from, std::vector<float>& to)
        {
            constexpr float kShare = 1.0f / (2 * kBlur + 1);
            for (int row = 0; row < kSide; ++row)
            {
                const float* cells = from.data() + static_cast<std::ptrdiff_t>(row) * kSide;
                const auto at = [cells](int column) { return cells[std::clamp(column, 0, kSide - 1)]; };
                float sum = 0.0f;
                for (int column = -kBlur; column <= kBlur; ++column)
                {
                    sum += at(column);
                }
                for (int column = 0; column < kSide; ++column)
                {
                    to[static_cast<std::size_t>(column) * kSide + row] = sum * kShare;
                    sum += at(column + kBlur + 1) - at(column - kBlur);
                }
            }
        }
    }

    void Fog::Read(std::optional<map::GroundPoint> player)
    {
        density_.clear();
        if (CTheZones::TotalNumberExploredTerritories >= kEnough)
        {
            return;
        }
        std::array<bool, kSquares * kSquares> visited{};
        for (int i = 0; i < kSquares * kSquares; ++i)
        {
            const float x = (static_cast<float>(i % kSquares) + 0.5f) * kSquare - map::kEdge;
            const float y = (static_cast<float>(i / kSquares) + 0.5f) * kSquare - map::kEdge;
            visited[i] = CTheZones::GetCurrentZoneLockedOrUnlocked(x, y);
        }
        const auto squareAt = [](float x, float y)
        {
            const auto number = [](float place)
            { return std::clamp(static_cast<int>((place + map::kEdge) / kSquare), 0, kSquares - 1); };
            return static_cast<std::size_t>(number(y) * kSquares + number(x));
        };
        if (player)
        {
            visited[squareAt(player->x, player->y)] = true;
        }
        const auto isClear = [&](float x, float y)
        { return std::max(std::abs(x), std::abs(y)) < kLastPlace && visited[squareAt(x, y)]; };

        const auto net = MakeNet();
        density_.resize(static_cast<std::size_t>(kSide) * kSide);
        std::size_t cell = 0;
        for (int row = 0; row < kSide; ++row)
        {
            const float y = (static_cast<float>(row) + 0.5f) * kCell - kHalf;
            for (int column = 0; column < kSide; ++column)
            {
                const float x = (static_cast<float>(column) + 0.5f) * kCell - kHalf;
                const Shift shift = ShiftAt(net, x, y);
                density_[cell++] = isClear(x + shift.x, y + shift.y) ? 0.0f : 1.0f;
            }
        }
        // Two times in each direction make a smooth slope.
        std::vector<float> turned(density_.size());
        for (int i = 0; i < 2; ++i)
        {
            BlurAndTurn(density_, turned);
            BlurAndTurn(turned, density_);
        }
    }

    void Fog::Densities(float x, float y, float step, std::span<float> result) const
    {
        if (density_.empty())
        {
            std::ranges::fill(result, 0.0f);
            return;
        }
        constexpr float kLast = kSide - 1.001f;
        const float row = std::clamp((y + kHalf) / kCell - 0.5f, 0.0f, kLast);
        const int low = static_cast<int>(row);
        const float up = row - static_cast<float>(low);
        const float* cells = density_.data() + static_cast<std::ptrdiff_t>(low) * kSide;
        for (float& density : result)
        {
            const float column = std::clamp((x + kHalf) / kCell - 0.5f, 0.0f, kLast);
            const float* cell = cells + static_cast<int>(column);
            const float right = column - std::floor(column);
            const float lower = cell[0] + (cell[1] - cell[0]) * right;
            const float upper = cell[kSide] + (cell[kSide + 1] - cell[kSide]) * right;
            density = lower + (upper - lower) * up;
            x += step;
        }
    }

    bool Fog::Hides(float x, float y) const
    {
        float density = 0.0f;
        Densities(x, y, 0.0f, {&density, 1});
        return density > 0.5f;
    }
}
