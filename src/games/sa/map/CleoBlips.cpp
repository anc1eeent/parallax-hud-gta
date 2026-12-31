#include "games/sa/map/CleoBlips.h"

#include <plugin.h>
#include <CEntity.h>
#include <CRadar.h>
#include <CSprite2d.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <utility>

#include "core/Log.h"

namespace parallax::sa::cleo_blips
{
    namespace
    {
        // One mark as CLEO+ keeps it. Found by sdksahintr-lab.
        struct Entry
        {
            CEntity* entity; // what the mark is on, or null for a place
            float x;
            float y;
            std::uint8_t red, green, blue, alpha;
            CSprite2d* picture;
            int sprite; // eRadarSprite, or -1 for a picture of the script
            float size;
            bool shortRange;
        };
        static_assert(sizeof(Entry) == 0x20);
        static_assert(offsetof(Entry, picture) == 0x10);
        static_assert(offsetof(Entry, shortRange) == 0x1C);

        // The list belongs to another program, and a wrong guess about it must not crash the game.
        bool CanRead(const void* address, std::size_t size)
        {
            const auto begin = reinterpret_cast<std::uintptr_t>(address);
            if (begin == 0 || size == 0 || begin + size < begin)
            {
                return false;
            }
            for (std::uintptr_t at = begin; at < begin + size;)
            {
                MEMORY_BASIC_INFORMATION region{};
                if (VirtualQuery(reinterpret_cast<const void*>(at), &region, sizeof(region)) == 0 ||
                    region.State != MEM_COMMIT || (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
                {
                    return false;
                }
                at = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
            }
            return true;
        }

        // Where CLEO+ keeps the beginning and the end of its list: a std::vector<Entry*>.
        struct List
        {
            Entry** const* begin = nullptr;
            Entry** const* end = nullptr;
        };

        // The code of CLEO+ that draws the marks begins with loading both. It is at this place in the version that More
        // Radar Icons comes with.
        List FindList(HMODULE cleoPlus)
        {
            constexpr std::uintptr_t kDrawing = 0x42B74;
            constexpr std::size_t kLength = 19;
            const auto* code = reinterpret_cast<const std::uint8_t*>(cleoPlus) + kDrawing;
            if (!CanRead(code, kLength))
            {
                return {};
            }
            const auto are = [code](std::size_t at, std::string_view bytes)
            { return std::memcmp(code + at, bytes.data(), bytes.size()) == 0; };
            // mov ecx, [end]; mov eax, ecx; mov esi, [begin]; sub eax, esi; sar eax, 2
            if (!are(0, "\x8B\x0D") || !are(6, "\x8B\xC1\x8B\x35") || !are(14, "\x2B\xC6\xC1\xF8\x02"))
            {
                return {};
            }
            std::uintptr_t begin = 0;
            std::uintptr_t end = 0;
            std::memcpy(&end, code + 2, sizeof(end));
            std::memcpy(&begin, code + 10, sizeof(begin));
            if (end != begin + sizeof(void*) || !CanRead(reinterpret_cast<const void*>(begin), 2 * sizeof(void*)))
            {
                return {};
            }
            return {reinterpret_cast<Entry** const*>(begin), reinterpret_cast<Entry** const*>(end)};
        }

        // Nothing if the picture can't be drawn.
        RwTexture* TextureOf(const Entry& entry)
        {
            if (!CanRead(entry.picture, sizeof(CSprite2d)))
            {
                return nullptr;
            }
            RwTexture* texture = entry.picture->m_pTexture;
            if (!CanRead(texture, sizeof(RwTexture)) || !CanRead(texture->raster, sizeof(RwRaster)) ||
                texture->raster->width <= 0 || texture->raster->height <= 0)
            {
                return nullptr;
            }
            return texture;
        }

        std::string NameOf(const RwTexture& texture)
        {
            std::string name(texture.name, strnlen(texture.name, sizeof(texture.name)));
            for (char& letter : name)
            {
                letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
            }
            return name;
        }

        // False if the mark has no place that could be on the map.
        bool FindPlace(const Entry& entry, Mark& mark)
        {
            mark.x = entry.x;
            mark.y = entry.y;
            if (entry.entity)
            {
                if (!CanRead(entry.entity, sizeof(CEntity)) ||
                    (entry.entity->m_matrix && !CanRead(entry.entity->m_matrix, sizeof(CMatrix))))
                {
                    return false;
                }
                const CVector place = entry.entity->GetPosition();
                mark.x = place.x;
                mark.y = place.y;
                mark.z = place.z;
            }
            constexpr float kFarthest = 10000.0f; // the state ends at 3000, and the sea goes on
            return std::abs(mark.x) < kFarthest && std::abs(mark.y) < kFarthest &&
                   (!mark.z || std::abs(*mark.z) < kFarthest);
        }
    }

    std::vector<Mark> Read()
    {
        // Looked up until it is there: CLEO loads its plugins after this mod.
        static HMODULE known = nullptr;
        static List list;
        HMODULE cleoPlus = GetModuleHandleW(L"CLEO+.cleo");
        if (!cleoPlus)
        {
            return {};
        }
        const bool first = cleoPlus != known;
        if (first)
        {
            known = cleoPlus;
            list = FindList(cleoPlus);
            if (!list.begin)
            {
                log::Warning("This version of CLEO+ keeps its marks elsewhere: they are not on the 3D map");
            }
        }
        if (!list.begin)
        {
            return {};
        }

        constexpr std::size_t kMost = 4096;
        Entry** const begin = *list.begin;
        Entry** const end = *list.end;
        const std::size_t count = begin && end > begin ? static_cast<std::size_t>(end - begin) : 0;
        if (count == 0 || count > kMost || !CanRead(begin, count * sizeof(Entry*)))
        {
            return {};
        }

        std::vector<Mark> marks;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (!CanRead(begin[i], sizeof(Entry)))
            {
                continue;
            }
            const Entry& entry = *begin[i];
            Mark mark;
            if (entry.alpha == 0 || entry.sprite == RADAR_SPRITE_WAYPOINT || !FindPlace(entry, mark))
            {
                continue;
            }
            if (entry.sprite > 0 && entry.sprite < RADAR_SPRITE_COUNT)
            {
                mark.sprite = entry.sprite;
            }
            else
            {
                mark.texture = TextureOf(entry);
                if (!mark.texture)
                {
                    continue;
                }
                mark.textureName = NameOf(*mark.texture);
            }
            mark.color = {entry.red, entry.green, entry.blue, 255};
            mark.shortRange = entry.shortRange;
            marks.push_back(std::move(mark));
        }
        if (first)
        {
            log::Info("CLEO+ has {} marks, {} of them for the 3D map", count, marks.size());
        }
        return marks;
    }
}
