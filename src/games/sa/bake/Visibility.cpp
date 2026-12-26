#include "games/sa/bake/Visibility.h"

#include <emmintrin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <numbers>

#include "core/bake/Pool.h"
#include "core/bake/Raster.h"

namespace parallax::sa::baker
{
    namespace
    {
        constexpr float kPixel = 0.4f; // meters
        constexpr int kTile = 512;     // pixels along the side of the pictures that are drawn
        constexpr int kCell = 48;      // meters along the side of a group of faces
        constexpr int kCells = kMapSide / kCell;

        // Of two faces in the same place the first one stays. The ground comes before the things that stand on it.
        constexpr int kGroups = 4;

        int GroupOf(Kind kind)
        {
            switch (kind)
            {
            case Kind::Ground:
            case Kind::Water:
                return 0;
            case Kind::Concrete:
            case Kind::Steel:
                return 1;
            case Kind::House:
                return 2;
            case Kind::Rock:
                return 3;
            case Kind::Bars:
            case Kind::Nothing:
                break;
            }
            return -1;
        }

        // The sides that the map is looked at from: all around, at several angles, and straight from above.
        std::vector<Vec3> ViewDirections()
        {
            struct Ring
            {
                float height; // degrees over the horizon
                int count;
                float turn; // of the first one, as a part of the step to the next
            };
            constexpr Ring kRings[] = {{90, 1, 0.0f}, {72, 4, 0.5f}, {50, 8, 0.25f}, {31, 12, 0.5f}, {17, 12, 0.0f}};
            std::vector<Vec3> directions;
            for (const Ring& ring : kRings)
            {
                const float height = ring.height * std::numbers::pi_v<float> / 180.0f;
                for (int i = 0; i < ring.count; ++i)
                {
                    const float angle = 2.0f * std::numbers::pi_v<float> * (static_cast<float>(i) + ring.turn) /
                                        static_cast<float>(ring.count);
                    directions.push_back(
                        {std::cos(height) * std::cos(angle), std::cos(height) * std::sin(angle), std::sin(height)});
                }
            }
            return directions;
        }

        // Faces that lie close together.
        struct Group
        {
            std::uint32_t first = 0;
            std::uint32_t count = 0;
            Vec3 low;
            Vec3 high;
        };

        // A picture of the world without perspective. A point has a place in it, in pixels, and a distance that grows
        // towards the viewer.
        class View
        {
        public:
            explicit View(const Vec3& direction)
            {
                const float flat = std::hypot(direction.x, direction.y);
                const Vec3 right = flat > 1e-6f ? Vec3{-direction.y / flat, direction.x / flat, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
                const Vec3 up = Cross(direction, right);
                constexpr float kScale = 1.0f / kPixel;
                east_ = _mm_setr_ps(right.x * kScale, up.x * kScale, direction.x, 0.0f);
                north_ = _mm_setr_ps(right.y * kScale, up.y * kScale, direction.y, 0.0f);
                upwards_ = _mm_setr_ps(right.z * kScale, up.z * kScale, direction.z, 0.0f);
            }

            // Right, up and towards the viewer.
            __m128 operator()(const Vec3& point) const
            {
                return _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(point.x), east_), _mm_mul_ps(_mm_set1_ps(point.y), north_)),
                                  _mm_mul_ps(_mm_set1_ps(point.z), upwards_));
            }

        private:
            __m128 east_;
            __m128 north_;
            __m128 upwards_;
        };

        template <int Lane>
        float Get(__m128 values)
        {
            return _mm_cvtss_f32(_mm_shuffle_ps(values, values, _MM_SHUFFLE(Lane, Lane, Lane, Lane)));
        }

        __m128 Choose(__m128 mask, __m128 yes, __m128 no)
        {
            return _mm_or_ps(_mm_and_ps(mask, yes), _mm_andnot_ps(mask, no));
        }

        // A piece of such a picture: the nearest face in every pixel.
        //
        // Baking the map draws billions of pixels here, so this is written for the four numbers that a processor can work
        // on at once, and it avoids most of the work. The picture consists of small blocks. A block with nothing to find
        // out is never drawn, and each of them knows how far away its farthest pixel is, so whatever lies behind that is
        // left out at once.
        class Picture
        {
        public:
            Picture() : pixels_(static_cast<std::size_t>(kBlocks) * kBlocks * kGroupsInBlock), farthest_(kBlocks * kBlocks)
            {
            }

            // `left` and `bottom` are the place of the first pixel in the whole picture.
            void Start(int left, int bottom)
            {
                origin_ = _mm_setr_ps(static_cast<float>(left), static_cast<float>(bottom), 0.0f, 0.0f);
                wanted_.fill(0);
            }

            // Only the blocks with faces that nobody has seen yet are drawn. This has to be called for all of them before
            // Clear.
            void Want(__m128 a, __m128 b, __m128 c)
            {
                const Box box = BoxOf(_mm_sub_ps(a, origin_), _mm_sub_ps(b, origin_), _mm_sub_ps(c, origin_));
                if (!box.IsEmpty())
                {
                    for (int row = box.bottom / kBlock; row <= box.top / kBlock; ++row)
                    {
                        wanted_[row] |= Columns(box.left, box.right);
                    }
                }
            }

            // Prepares the blocks that will be drawn. Returns false if there are none.
            bool Clear()
            {
                bool isWanted = false;
                ForEachBlock([&](std::size_t block)
                {
                    std::fill_n(&pixels_[block * kGroupsInBlock], kGroupsInBlock,
                                Pixels{_mm_set1_ps(kVeryFar), _mm_set1_epi32(kNobody)});
                    farthest_[block] = {};
                    isWanted = true;
                });
                return isWanted;
            }

            // A box given in pixels of the whole picture.
            bool IsWanted(const Window& box) const
            {
                const int left = static_cast<int>(Get<0>(origin_));
                const int bottom = static_cast<int>(Get<1>(origin_));
                return IsWanted(Box{std::max(box.left - left, 0), std::max(box.bottom - bottom, 0),
                                    std::min(box.right - left, kTile - 1), std::min(box.top - bottom, kTile - 1)});
            }

            // Of two faces in the same place the one with the lower number is visible.
            void Draw(__m128 a, __m128 b, __m128 c, int number)
            {
                a = _mm_sub_ps(a, origin_);
                b = _mm_sub_ps(b, origin_);
                c = _mm_sub_ps(c, origin_);
                // Most faces of a group lie in another piece of the picture, and many are smaller than a pixel.
                const Box box = BoxOf(a, b, c);
                if (box.IsEmpty() || !IsWanted(box))
                {
                    return;
                }

                const float ax = Get<0>(a);
                const float ay = Get<1>(a);
                const float bx = Get<0>(b);
                const float by = Get<1>(b);
                const float cx = Get<0>(c);
                const float cy = Get<1>(c);
                const float cz = Get<2>(c);
                const float area = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
                if (std::fabs(area) < 1e-7f)
                {
                    return;
                }
                // How much of each corner a pixel has, and its distance: the first pixel of the box, and how the four
                // numbers change to the right and upwards.
                constexpr float kTolerance = 1e-5f;
                const float factor = 1.0f / area;
                const float stepA = (by - cy) * factor;
                const float stepB = (cy - ay) * factor;
                const float riseA = (cx - bx) * factor;
                const float riseB = (ax - cx) * factor;
                const float az = Get<2>(a) - cz;
                const float bz = Get<2>(b) - cz;
                const float x = static_cast<float>(box.left) + 0.5f - cx;
                const float y = static_cast<float>(box.bottom) + 0.5f - cy;
                const float shareA = stepA * x + riseA * y;
                const float shareB = stepB * x + riseB * y;
                const Plane plane{_mm_setr_ps(shareA + kTolerance, shareB + kTolerance, 1.0f - shareA - shareB + kTolerance,
                                              cz + shareA * az + shareB * bz),
                                  _mm_setr_ps(stepA, stepB, -stepA - stepB, stepA * az + stepB * bz),
                                  _mm_setr_ps(riseA, riseB, -riseA - riseB, riseA * az + riseB * bz)};
                const float nearest = cz + std::max({az, bz, 0.0f});
                DrawBlocks(box, plane, nearest, _mm_set1_epi32(number));
            }

            // Calls use(number) for the faces that are still visible, often several times for one.
            template <typename Use>
            void ForEachVisible(Use&& use) const
            {
                __m128i last = _mm_set1_epi32(kNobody);
                ForEachBlock([&](std::size_t block)
                {
                    for (std::size_t i = block * kGroupsInBlock; i < (block + 1) * kGroupsInBlock; ++i)
                    {
                        const __m128i now = pixels_[i].faces;
                        if (_mm_movemask_epi8(_mm_cmpeq_epi32(now, last)) == 0xFFFF)
                        {
                            continue;
                        }
                        last = now;
                        alignas(16) int faces[4];
                        _mm_store_si128(reinterpret_cast<__m128i*>(faces), last);
                        for (const int face : faces)
                        {
                            if (face != kNobody)
                            {
                                use(face);
                            }
                        }
                    }
                });
            }

        private:
            static constexpr int kBlock = 8; // pixels along its side
            static constexpr int kBlocks = kTile / kBlock;
            static constexpr int kGroupsInRow = kBlock / 4;
            static constexpr std::size_t kGroupsInBlock = static_cast<std::size_t>(kGroupsInRow) * kBlock;
            static constexpr int kNobody = std::numeric_limits<int>::max();
            static constexpr float kVeryFar = -1e9f;
            // Faces whose distances differ by less than this, in meters, are in the same place.
            static constexpr float kSame = 0.02f;

            // Four pixels side by side.
            struct Pixels
            {
                __m128 distances;
                __m128i faces;
            };

            // Something that nothing in the block is farther away than.
            struct Farthest
            {
                float distance = kVeryFar;
                int draws = 0; // since this was looked up
            };

            // The first and the last pixels of a triangle.
            struct Box
            {
                int left;
                int bottom;
                int right;
                int top;

                bool IsEmpty() const
                {
                    return left > right || bottom > top;
                }
            };

            // The shares of the three corners and the distance, as they change over the picture.
            struct Plane
            {
                __m128 start;
                __m128 step;
                __m128 rise;
            };

            using Bits = std::uint64_t; // one for each block in a row
            static_assert(kBlocks <= 64);

            static Bits Columns(int left, int right)
            {
                return (~Bits{0} >> (63 - right / kBlock)) & (~Bits{0} << (left / kBlock));
            }

            static __m128i RoundUp(__m128 values)
            {
                const __m128i cut = _mm_cvttps_epi32(values);
                const __m128 isLower = _mm_cmplt_ps(_mm_cvtepi32_ps(cut), values);
                return _mm_sub_epi32(cut, _mm_castps_si128(isLower)); // a true lane is -1
            }

            static Box BoxOf(__m128 a, __m128 b, __m128 c)
            {
                const __m128 half = _mm_set1_ps(0.5f);
                const __m128 low = _mm_max_ps(_mm_sub_ps(_mm_min_ps(a, _mm_min_ps(b, c)), half), _mm_setzero_ps());
                const __m128 high = _mm_min_ps(_mm_sub_ps(_mm_max_ps(a, _mm_max_ps(b, c)), half), _mm_set1_ps(kTile - 1.0f));
                if ((_mm_movemask_ps(_mm_cmpgt_ps(low, high)) & 3) != 0)
                {
                    return {1, 1, 0, 0};
                }
                const __m128i first = RoundUp(low);
                const __m128i last = _mm_cvttps_epi32(high);
                return {_mm_cvtsi128_si32(first), _mm_cvtsi128_si32(_mm_shuffle_epi32(first, 1)), _mm_cvtsi128_si32(last),
                        _mm_cvtsi128_si32(_mm_shuffle_epi32(last, 1))};
            }

            bool IsWanted(const Box& box) const
            {
                if (box.IsEmpty())
                {
                    return false;
                }
                const Bits columns = Columns(box.left, box.right);
                for (int row = box.bottom / kBlock; row <= box.top / kBlock; ++row)
                {
                    if ((wanted_[row] & columns) != 0)
                    {
                        return true;
                    }
                }
                return false;
            }

            // Calls use(block) for every wanted block.
            template <typename Use>
            void ForEachBlock(Use&& use) const
            {
                for (int row = 0; row < kBlocks; ++row)
                {
                    for (Bits bits = wanted_[row]; bits != 0; bits &= bits - 1)
                    {
                        use(static_cast<std::size_t>(row) * kBlocks + std::countr_zero(bits));
                    }
                }
            }

            void DrawBlocks(const Box& box, const Plane& plane, float nearest, __m128i number)
            {
                // From the first pixel of a block, how far the four numbers can go up and down within the block.
                const __m128 zero = _mm_setzero_ps();
                const __m128 across = _mm_mul_ps(plane.step, _mm_set1_ps(kBlock - 1.0f));
                const __m128 along = _mm_mul_ps(plane.rise, _mm_set1_ps(kBlock - 1.0f));
                const __m128 most = _mm_add_ps(_mm_max_ps(across, zero), _mm_max_ps(along, zero));
                const __m128 least = _mm_add_ps(_mm_min_ps(across, zero), _mm_min_ps(along, zero));
                const __m128 nextBlock = _mm_mul_ps(plane.step, _mm_set1_ps(kBlock));
                const Bits columns = Columns(box.left, box.right);
                for (int row = box.bottom / kBlock; row <= box.top / kBlock; ++row)
                {
                    Bits wanted = wanted_[row] & columns;
                    const __m128 right = _mm_set1_ps(static_cast<float>(-box.left));
                    const __m128 up = _mm_set1_ps(static_cast<float>(row * kBlock - box.bottom));
                    const __m128 offset = _mm_add_ps(_mm_mul_ps(plane.step, right), _mm_mul_ps(plane.rise, up));
                    const __m128 start = _mm_add_ps(plane.start, offset);
                    for (; wanted != 0; wanted &= wanted - 1)
                    {
                        const int column = std::countr_zero(wanted);
                        const __m128 first = _mm_add_ps(start, _mm_mul_ps(nextBlock, _mm_set1_ps(static_cast<float>(column))));
                        const __m128 highest = _mm_add_ps(first, most);
                        const std::size_t block = static_cast<std::size_t>(row) * kBlocks + column;
                        if ((_mm_movemask_ps(highest) & 7) != 0 ||
                            std::min(Get<3>(highest), nearest) < farthest_[block].distance - kSame)
                        {
                            continue;
                        }
                        const __m128 lowest = _mm_add_ps(first, least);
                        Pixels* pixels = &pixels_[block * kGroupsInBlock];
                        if ((_mm_movemask_ps(lowest) & 7) == 0)
                        {
                            DrawWhole(pixels, Get<3>(first), Get<3>(plane.step), Get<3>(plane.rise), number);
                            farthest_[block].distance = std::max(farthest_[block].distance, Get<3>(lowest) - kSame);
                        }
                        else
                        {
                            DrawPart(pixels, box, column, row, first, plane, number);
                            LookUpFarthest(block);
                        }
                    }
                }
            }

            // Four pixels: which of them does the face win?
            static void Compare(Pixels& pixels, __m128 belongs, __m128 now, __m128i number)
            {
                const __m128 old = pixels.distances;
                const __m128 same = _mm_set1_ps(kSame);
                const __m128 isNearer = _mm_cmpgt_ps(now, _mm_add_ps(old, same));
                const __m128 isSame = _mm_and_ps(_mm_cmpgt_ps(now, _mm_sub_ps(old, same)),
                                                 _mm_castsi128_ps(_mm_cmplt_epi32(number, pixels.faces)));
                const __m128 wins = _mm_and_ps(belongs, _mm_or_ps(isNearer, isSame));
                if (_mm_movemask_ps(wins) == 0)
                {
                    return;
                }
                const __m128i mask = _mm_castps_si128(wins);
                pixels.distances = Choose(wins, _mm_max_ps(now, old), old);
                pixels.faces = _mm_or_si128(_mm_and_si128(mask, number), _mm_andnot_si128(mask, pixels.faces));
            }

            static __m128 Spread(float value, float step)
            {
                return _mm_add_ps(_mm_set1_ps(value), _mm_mul_ps(_mm_set1_ps(step), _mm_setr_ps(0.0f, 1.0f, 2.0f, 3.0f)));
            }

            static void DrawWhole(Pixels* pixels, float distance, float step, float rise, __m128i number)
            {
                const __m128 all = _mm_castsi128_ps(_mm_set1_epi32(-1));
                __m128 left = Spread(distance, step);
                __m128 right = _mm_add_ps(left, _mm_set1_ps(4.0f * step));
                const __m128 up = _mm_set1_ps(rise);
                for (int row = 0; row < kBlock; ++row, pixels += kGroupsInRow)
                {
                    Compare(pixels[0], all, left, number);
                    Compare(pixels[1], all, right, number);
                    left = _mm_add_ps(left, up);
                    right = _mm_add_ps(right, up);
                }
            }

            static void DrawPart(Pixels* pixels, const Box& box, int column, int row, __m128 first, const Plane& plane,
                                 __m128i number)
            {
                const int bottom = std::max(box.bottom - row * kBlock, 0);
                const int top = std::min(box.top - row * kBlock, kBlock - 1);
                const int left = std::max(box.left - column * kBlock, 0) / 4;
                const int right = std::min(box.right - column * kBlock, kBlock - 1) / 4;
                first = _mm_add_ps(first, _mm_mul_ps(plane.rise, _mm_set1_ps(static_cast<float>(bottom))));
                first = _mm_add_ps(first, _mm_mul_ps(plane.step, _mm_set1_ps(static_cast<float>(4 * left))));
                __m128 rowA = Spread(Get<0>(first), Get<0>(plane.step));
                __m128 rowB = Spread(Get<1>(first), Get<1>(plane.step));
                __m128 rowC = Spread(Get<2>(first), Get<2>(plane.step));
                __m128 rowDistance = Spread(Get<3>(first), Get<3>(plane.step));
                const __m128 upA = _mm_shuffle_ps(plane.rise, plane.rise, _MM_SHUFFLE(0, 0, 0, 0));
                const __m128 upB = _mm_shuffle_ps(plane.rise, plane.rise, _MM_SHUFFLE(1, 1, 1, 1));
                const __m128 upC = _mm_shuffle_ps(plane.rise, plane.rise, _MM_SHUFFLE(2, 2, 2, 2));
                const __m128 upDistance = _mm_shuffle_ps(plane.rise, plane.rise, _MM_SHUFFLE(3, 3, 3, 3));
                const __m128 next = _mm_mul_ps(plane.step, _mm_set1_ps(4.0f));
                const __m128 nextA = _mm_shuffle_ps(next, next, _MM_SHUFFLE(0, 0, 0, 0));
                const __m128 nextB = _mm_shuffle_ps(next, next, _MM_SHUFFLE(1, 1, 1, 1));
                const __m128 nextC = _mm_shuffle_ps(next, next, _MM_SHUFFLE(2, 2, 2, 2));
                const __m128 nextDistance = _mm_shuffle_ps(next, next, _MM_SHUFFLE(3, 3, 3, 3));
                for (int y = bottom; y <= top; ++y)
                {
                    __m128 a = rowA;
                    __m128 b = rowB;
                    __m128 c = rowC;
                    __m128 now = rowDistance;
                    for (int x = left; x <= right; ++x)
                    {
                        const __m128 lowest = _mm_min_ps(a, _mm_min_ps(b, c));
                        Compare(pixels[y * kGroupsInRow + x], _mm_cmpge_ps(lowest, _mm_setzero_ps()), now, number);
                        a = _mm_add_ps(a, nextA);
                        b = _mm_add_ps(b, nextB);
                        c = _mm_add_ps(c, nextC);
                        now = _mm_add_ps(now, nextDistance);
                    }
                    rowA = _mm_add_ps(rowA, upA);
                    rowB = _mm_add_ps(rowB, upB);
                    rowC = _mm_add_ps(rowC, upC);
                    rowDistance = _mm_add_ps(rowDistance, upDistance);
                }
            }

            // A block that many small faces cover has a farthest pixel as well.
            void LookUpFarthest(std::size_t block)
            {
                constexpr int kEvery = 6; // often enough to be useful, and seldom enough to cost little
                Farthest& farthest = farthest_[block];
                if (++farthest.draws < kEvery)
                {
                    return;
                }
                farthest.draws = 0;
                const Pixels* pixels = &pixels_[block * kGroupsInBlock];
                __m128 lowest = pixels[0].distances;
                for (std::size_t i = 1; i < kGroupsInBlock; ++i)
                {
                    lowest = _mm_min_ps(lowest, pixels[i].distances);
                }
                lowest = _mm_min_ps(lowest, _mm_movehl_ps(lowest, lowest));
                farthest.distance = std::max(farthest.distance, std::min(Get<0>(lowest), Get<1>(lowest)));
            }

            __m128 origin_{};
            std::array<Bits, kBlocks> wanted_{};
            std::vector<Pixels> pixels_;
            std::vector<Farthest> farthest_;
        };

        // The faces in the order of their groups: first by what they are, then by place. Their corners are copied, because
        // it takes longer to collect them from all over the memory than to draw them.
        struct SortedFaces
        {
            std::vector<std::uint32_t> faces;
            std::vector<Triangle> triangles;
            std::vector<Group> groups;
        };

        SortedFaces SortFaces(const World& world, const std::vector<Kind>& kinds)
        {
            const auto groupOf = [&](std::uint32_t face) -> int
            {
                const int group = GroupOf(kinds[face]);
                if (group < 0)
                {
                    return -1;
                }
                const Vec3 middle = world.At(face).Middle();
                const int x = std::clamp(PixelOf(middle.x, kCell), 0, kCells - 1);
                const int y = std::clamp(PixelOf(middle.y, kCell), 0, kCells - 1);
                return (group * kCells + y) * kCells + x;
            };
            SortedFaces sorted;
            sorted.groups.resize(static_cast<std::size_t>(kGroups) * kCells * kCells);
            for (std::uint32_t face = 0; face < world.faces.size(); ++face)
            {
                if (const int group = groupOf(face); group >= 0)
                {
                    ++sorted.groups[group].count;
                }
            }
            std::uint32_t total = 0;
            for (Group& group : sorted.groups)
            {
                constexpr float kFar = 1e9f;
                group.first = total;
                group.low = {kFar, kFar, kFar};
                group.high = {-kFar, -kFar, -kFar};
                total += group.count;
                group.count = 0;
            }
            sorted.faces.resize(total);
            sorted.triangles.resize(total);
            for (std::uint32_t face = 0; face < world.faces.size(); ++face)
            {
                const int number = groupOf(face);
                if (number < 0)
                {
                    continue;
                }
                Group& group = sorted.groups[number];
                const Triangle triangle = world.At(face);
                sorted.faces[group.first + group.count] = face;
                sorted.triangles[group.first + group.count] = triangle;
                ++group.count;
                for (const Vec3& corner : {triangle.a, triangle.b, triangle.c})
                {
                    group.low = {std::min(group.low.x, corner.x), std::min(group.low.y, corner.y),
                                 std::min(group.low.z, corner.z)};
                    group.high = {std::max(group.high.x, corner.x), std::max(group.high.y, corner.y),
                                  std::max(group.high.z, corner.z)};
                }
            }
            std::erase_if(sorted.groups, [](const Group& group) { return group.count == 0; });
            return sorted;
        }

        // Where a group is in a picture.
        struct GroupBox
        {
            Window pixels;
            float nearest; // distance to the viewer
        };

        GroupBox BoxOf(const Group& group, const View& view)
        {
            float left = std::numeric_limits<float>::max();
            float bottom = left;
            float right = -left;
            float top = -left;
            float nearest = -left;
            for (int i = 0; i < 8; ++i)
            {
                const __m128 corner = view({(i & 1) != 0 ? group.high.x : group.low.x, (i & 2) != 0 ? group.high.y : group.low.y,
                                            (i & 4) != 0 ? group.high.z : group.low.z});
                left = std::min(left, Get<0>(corner));
                right = std::max(right, Get<0>(corner));
                bottom = std::min(bottom, Get<1>(corner));
                top = std::max(top, Get<1>(corner));
                nearest = std::max(nearest, Get<2>(corner));
            }
            const auto pixel = [](float place) { return static_cast<int>(std::floor(place)); };
            return {{pixel(left), pixel(bottom), pixel(right) + 1, pixel(top) + 1}, nearest};
        }

        // The same box in tiles.
        Window TilesOf(const Window& box)
        {
            const auto tile = [](int pixel) { return pixel >= 0 ? pixel / kTile : (pixel + 1) / kTile - 1; };
            return {tile(box.left), tile(box.bottom), tile(box.right) + 1, tile(box.top) + 1};
        }
    }

    std::vector<std::uint8_t> FindVisibleFaces(const World& world, const std::vector<Kind>& kinds, const Workers& workers)
    {
        const SortedFaces sorted = SortFaces(world, kinds);
        const std::vector<Group>& groups = sorted.groups;
        std::vector<std::uint8_t> visible(world.faces.size());
        // The faces of each group that nobody has seen yet.
        std::vector<std::vector<std::uint32_t>> unseen(groups.size());
        std::vector<GroupBox> boxes(groups.size());
        bake::Pool<Picture> pictures;
        for (const Vec3& direction : ViewDirections())
        {
            const View view(direction);
            Window all{std::numeric_limits<int>::max(), std::numeric_limits<int>::max(), std::numeric_limits<int>::min(),
                       std::numeric_limits<int>::min()};
            workers.ForEach(groups.size(), [&](std::size_t i)
            {
                boxes[i] = BoxOf(groups[i], view);
                unseen[i].clear();
                for (std::uint32_t face = groups[i].first; face < groups[i].first + groups[i].count; ++face)
                {
                    if (visible[sorted.faces[face]] == 0)
                    {
                        unseen[i].push_back(face);
                    }
                }
            });
            for (const GroupBox& box : boxes)
            {
                const Window tiles = TilesOf(box.pixels);
                all = {std::min(all.left, tiles.left), std::min(all.bottom, tiles.bottom), std::max(all.right, tiles.right),
                       std::max(all.top, tiles.top)};
            }
            if (groups.empty())
            {
                break;
            }
            // The groups of each tile.
            std::vector<std::vector<std::uint32_t>> groupsOf(static_cast<std::size_t>(all.Width()) * all.Height());
            for (std::uint32_t i = 0; i < groups.size(); ++i)
            {
                const Window tiles = TilesOf(boxes[i].pixels);
                for (int y = tiles.bottom; y < tiles.top; ++y)
                {
                    for (int x = tiles.left; x < tiles.right; ++x)
                    {
                        groupsOf[static_cast<std::size_t>(y - all.bottom) * all.Width() + (x - all.left)].push_back(i);
                    }
                }
            }
            workers.ForEach(groupsOf.size(), [&](std::size_t tile)
            {
                const auto picture = pictures.Borrow();
                picture->Start((all.left + static_cast<int>(tile % all.Width())) * kTile,
                               (all.bottom + static_cast<int>(tile / all.Width())) * kTile);
                for (const std::uint32_t number : groupsOf[tile])
                {
                    for (const std::uint32_t i : unseen[number])
                    {
                        const Triangle& triangle = sorted.triangles[i];
                        picture->Want(view(triangle.a), view(triangle.b), view(triangle.c));
                    }
                }
                if (!picture->Clear())
                {
                    return;
                }
                // What is near hides the rest, so it comes first.
                std::ranges::sort(groupsOf[tile], std::greater{}, [&](std::uint32_t number) { return boxes[number].nearest; });
                for (const std::uint32_t number : groupsOf[tile])
                {
                    if (!picture->IsWanted(boxes[number].pixels))
                    {
                        continue;
                    }
                    const Group& group = groups[number];
                    for (std::uint32_t i = group.first; i < group.first + group.count; ++i)
                    {
                        const Triangle& triangle = sorted.triangles[i];
                        picture->Draw(view(triangle.a), view(triangle.b), view(triangle.c), static_cast<int>(i));
                    }
                }
                picture->ForEachVisible([&](int face)
                {
                    // Several threads may write the same 1.
                    std::atomic_ref(visible[sorted.faces[face]]).store(1, std::memory_order_relaxed);
                });
            });
        }
        return visible;
    }

    void KeepVisibleFaces(const std::vector<std::uint8_t>& visible, World& world, Ground& ground, Parts& parts)
    {
        const auto keep = [&visible](auto& values)
        {
            std::size_t kept = 0;
            for (std::size_t face = 0; face < values.size(); ++face)
            {
                if (visible[face] != 0)
                {
                    values[kept++] = values[face];
                }
            }
            values.resize(kept);
            values.shrink_to_fit();
        };
        for (WorldObject& object : world.objects)
        {
            const auto first = visible.begin() + object.firstFace;
            const auto left = std::count_if(first, first + object.faceCount, [](std::uint8_t value) { return value != 0; });
            object.faceCount = static_cast<std::uint32_t>(left);
        }
        std::uint32_t total = 0;
        for (WorldObject& object : world.objects)
        {
            object.firstFace = total;
            total += object.faceCount;
        }
        keep(world.faces);
        keep(world.textureOf);
        keep(world.objectOf);
        keep(ground.faces);
        keep(parts.kinds);
        keep(parts.partOf);
        world.coordinates = std::vector<std::vector<files::TextureCoordinate>>(); // {} would keep the memory

        // The corners that nobody needs anymore.
        constexpr std::uint32_t kUnused = std::numeric_limits<std::uint32_t>::max();
        std::vector<std::uint32_t> numbers(world.corners.size(), kUnused);
        for (const Corners& face : world.faces)
        {
            for (const std::uint32_t corner : face)
            {
                numbers[corner] = 0;
            }
        }
        std::uint32_t count = 0;
        for (std::size_t corner = 0; corner < numbers.size(); ++corner)
        {
            if (numbers[corner] != kUnused)
            {
                world.corners[count] = world.corners[corner];
                numbers[corner] = count++;
            }
        }
        world.corners.resize(count);
        world.corners.shrink_to_fit();
        for (Corners& face : world.faces)
        {
            for (std::uint32_t& corner : face)
            {
                corner = numbers[corner];
            }
        }
    }
}
