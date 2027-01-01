#include "games/sa/map/MoreRadarIcons.h"

#include <plugin.h>
#include <CClock.h>
#include <CKeyGen.h>
#include <CRunningScript.h>
#include <CStats.h>
#include <CTheScripts.h>
#include <CTxdStore.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace parallax::sa::more_radar_icons
{
    namespace
    {
        constexpr std::size_t kMostPlaces = 1000;

        std::filesystem::path FindConfig()
        {
            wchar_t exe[MAX_PATH]{};
            GetModuleFileNameW(nullptr, exe, MAX_PATH);
            const std::filesystem::path game = std::filesystem::path(exe).parent_path();
            std::error_code error;
            std::filesystem::path file = game / "cleo" / "More Radar Icons.cfg";
            if (std::filesystem::exists(file, error))
            {
                return file;
            }
            for (std::filesystem::recursive_directory_iterator entry(game / "modloader", error), end;
                 !error && entry != end; entry.increment(error))
            {
                if (entry->path().filename() == L"More Radar Icons.cfg")
                {
                    return entry->path();
                }
            }
            return {};
        }

        int Global(int index)
        {
            int value = 0;
            std::memcpy(&value, CTheScripts::ScriptSpace + index * 4, sizeof value);
            return value;
        }

        bool IsRunning(const char* name)
        {
            for (const CRunningScript* script = CTheScripts::pActiveScripts; script; script = script->m_pNext)
            {
                if (_strnicmp(script->m_szName, name, 8) == 0)
                {
                    return true;
                }
            }
            return false;
        }

        // Which of the game's icons the story has unlocked, as the mod's script decides it.
        bool IsUnlocked(int sprite)
        {
            const bool dating = (Global(390) & 2) != 0;
            switch (sprite)
            {
            case 22: // hospital
            case 30: // police
                return !IsRunning("garag1");
            case 7:  // barber
            case 29: // pizza
                return Global(448) >= 2;
            case 54: // gym
                return Global(1348) == 1;
            case 27: // mod garage
                return Global(452) >= 7;
            case 6: // Ammu-Nation
                return Global(2413) == 1;
            case 10: // restaurant
            case 14:
            case 17: // diner
            case 48: // club
            case 49: // bar
            case 50:
                return !dating;
            default:
                return true;
            }
        }

        // The "type" of a picture: 0 always, 1 triathlon, 2 Chiliad challenge, 3 burglary.
        bool IsOpen(int type)
        {
            if (type == 0)
            {
                return true;
            }
            if (CTheScripts::IsPlayerOnAMission())
            {
                return false;
            }
            switch (type)
            {
            case 1:
                return CClock::CurrentDay == 1 || CClock::CurrentDay == 7;
            case 2:
                return CStats::GetStatValue(181) > 1.0f && CClock::ms_nGameClockHours >= 7 &&
                       CClock::ms_nGameClockHours < 18;
            case 3:
                return Global(453) >= 1 && Global(165) != 1;
            default:
                return false;
            }
        }

        void AddEntrances(const std::string& wanted, const Place& icon, std::vector<Place>& places)
        {
            // The pool of the game's entrances: its items come first, their number is at 8.
            const auto* pool = *reinterpret_cast<const std::uint8_t* const*>(0x96A7D8);
            if (!pool)
            {
                return;
            }
            const auto* items = *reinterpret_cast<const std::uint8_t* const*>(pool);
            const int count = *reinterpret_cast<const int*>(pool + 8);
            for (int i = 0; i < count && places.size() < kMostPlaces; ++i)
            {
                const std::uint8_t* entrance = items + i * 0x3C;
                const auto flags = *reinterpret_cast<const std::uint16_t*>(entrance + 0x30);
                if (entrance[0x32] != 0 || (flags & (1 << 14)) == 0 || entrance[0] == 0 ||
                    _strnicmp(reinterpret_cast<const char*>(entrance), wanted.c_str(), 8) != 0)
                {
                    continue;
                }
                float area[4];
                std::memcpy(area, entrance + 8, sizeof area);
                Place place = icon;
                place.x = (area[0] + area[2]) * 0.5f;
                place.y = (area[1] + area[3]) * 0.5f;
                const float dx = place.x + 2661.6f; // the Jizzy club has two doors there
                const float dy = place.y - 1424.8f;
                if (dx * dx + dy * dy > 4.0f)
                {
                    places.push_back(place);
                }
            }
        }

        // 0: hospitals, 1: police stations.
        void AddRespawns(int kind, const Place& icon, std::vector<Place>& places)
        {
            if (kind != 0 && kind != 1)
            {
                return;
            }
            const float* points = *reinterpret_cast<const float* const*>(kind == 0 ? 0x5D379A : 0x5D37F9);
            const int count = *reinterpret_cast<const int*>(kind == 0 ? 0xA4326C : 0xA43268);
            for (int i = 0; points && i < count && places.size() < kMostPlaces; ++i)
            {
                Place place = icon;
                place.x = points[i * 3];
                place.y = points[i * 3 + 1];
                places.push_back(place);
            }
        }

        // The lines of one icon, up to "end".
        void ReadSection(std::istream& file, const Place& icon, bool shown, std::vector<Place>& places)
        {
            std::string line;
            while (std::getline(file, line))
            {
                if (_strnicmp(line.c_str(), "end", 3) == 0)
                {
                    return;
                }
                if (!shown || places.size() >= kMostPlaces)
                {
                    continue;
                }
                std::istringstream words(line);
                std::string word;
                words >> word;
                if (word == "coords")
                {
                    Place place = icon;
                    if (words >> place.x >> place.y)
                    {
                        places.push_back(place);
                    }
                }
                else if (word == "enex")
                {
                    std::string name;
                    if (words >> name)
                    {
                        AddEntrances(name, icon, places);
                    }
                }
                else if (word == "respawn_point")
                {
                    int kind = 0;
                    if (words >> kind)
                    {
                        AddRespawns(kind, icon, places);
                    }
                }
            }
        }
    }

    std::vector<Place> Read()
    {
        std::vector<Place> places;
        static const std::filesystem::path config = FindConfig();
        // The script loads this texture list when it starts.
        const int slot = CTxdStore::FindTxdSlot("radar_icons");
        if (config.empty() || slot == -1)
        {
            return places;
        }
        void* textures = plugin::CallAndReturn<void*, 0x408340, int>(slot);
        std::ifstream file(config);
        std::string line;
        while (std::getline(file, line))
        {
            std::istringstream words(line);
            std::string word;
            words >> word;
            if (word == "blip_sprite")
            {
                Place icon;
                if (words >> icon.sprite)
                {
                    ReadSection(file, icon, IsUnlocked(icon.sprite), places);
                }
            }
            else if (word == "texture" && textures)
            {
                std::string name;
                std::string label;
                int type = 0;
                if (words >> name >> label >> type && label == "type")
                {
                    Place icon;
                    icon.name = name;
                    icon.picture = plugin::CallAndReturn<void*, 0x734E50, void*, unsigned int>(
                                       textures, CKeyGen::GetUppercaseKey(name.c_str())) != nullptr;
                    ReadSection(file, icon, icon.picture && IsOpen(type), places);
                }
            }
        }
        return places;
    }
}
