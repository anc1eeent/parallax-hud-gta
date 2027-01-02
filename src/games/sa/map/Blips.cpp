#include "games/sa/map/Blips.h"

#include <plugin.h>
#include <CEntryExit.h>
#include <CPickups.h>
#include <CPools.h>
#include <CRadar.h>
#include <CTheScripts.h>
#include <CTheZones.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include "games/sa/Localization.h"
#include "games/sa/ModSettings.h"
#include "games/sa/Multiplayer.h"
#include "games/sa/map/CleoBlips.h"

namespace parallax::sa::blips
{
    namespace
    {
        using map_icons::Shape;
        using render::Color;

        // The colors of GTA 6's icons.
        constexpr std::uint32_t kGold = 0xF9D268;
        constexpr std::uint32_t kGreen = 0x62DC79;
        constexpr std::uint32_t kPink = 0xF9D8D2;
        constexpr std::uint32_t kPeriwinkle = 0xAFBDF7;
        constexpr std::uint32_t kPaleBlue = 0xC9E4F8;
        constexpr std::uint32_t kPeach = 0xFBDCAE;
        constexpr std::uint32_t kWhite = 0xF1F3F6;

        // How a mark looks, and the number of its name: the game's legend has the texts LG_01, LG_02 and so on.
        struct Kind
        {
            Section section = Section::Missions;
            Shape shape = Shape::Octagon;
            std::uint32_t color = kGold;
            int name = 0; // 0: such a mark never lies on the map
        };

        // By the number of the radar sprite.
        constexpr std::array<Kind, RADAR_SPRITE_COUNT> kKinds = []
        {
            std::array<Kind, RADAR_SPRITE_COUNT> kinds{};
            const auto mission = [&](int sprite, int name) { kinds[sprite] = {Section::Missions, Shape::Octagon, kGold, name}; };
            const auto place = [&](int sprite, Section section, std::uint32_t color, int name)
            { kinds[sprite] = {section, Shape::Square, color, name}; };
            const auto activity = [&](int sprite, int name)
            { kinds[sprite] = {Section::Activities, Shape::Crest, kPeriwinkle, name}; };
            const auto gang = [&](int sprite, std::uint32_t color, int name)
            { kinds[sprite] = {Section::Missions, Shape::Octagon, color, name}; };

            mission(RADAR_SPRITE_BIGSMOKE, 5);
            mission(RADAR_SPRITE_CATALINAPINK, 9);
            mission(RADAR_SPRITE_CESARVIAPANDO, 10);
            mission(RADAR_SPRITE_CJ, 12);
            mission(RADAR_SPRITE_CRASH1, 13);
            mission(RADAR_SPRITE_ENEMYATTACK, 16);
            mission(RADAR_SPRITE_FIRE, 17);
            mission(RADAR_SPRITE_LOGOSYNDICATE, 20);
            mission(RADAR_SPRITE_MADDOG, 21);
            mission(RADAR_SPRITE_MAFIACASINO, 22);
            mission(RADAR_SPRITE_MCSTRAP, 23);
            mission(RADAR_SPRITE_OGLOC, 25);
            mission(RADAR_SPRITE_RYDER, 31);
            mission(RADAR_SPRITE_QMARK, 63);
            mission(RADAR_SPRITE_SWEET, 35);
            mission(RADAR_SPRITE_THETRUTH, 37);
            mission(RADAR_SPRITE_TORENORANCH, 39);
            mission(RADAR_SPRITE_TRIADS, 40);
            mission(RADAR_SPRITE_TRIADSCASINO, 41);
            mission(RADAR_SPRITE_WOOZIE, 43);
            mission(RADAR_SPRITE_ZERO, 44);
            gang(RADAR_SPRITE_GANGB, 0x5CC8E8, 58);
            gang(RADAR_SPRITE_GANGP, 0xB98AE6, 59);
            gang(RADAR_SPRITE_GANGY, 0xF4E06A, 60);
            gang(RADAR_SPRITE_GANGN, 0x86A8E8, 61);
            gang(RADAR_SPRITE_GANGG, 0x6CCB6C, 62);

            kinds[RADAR_SPRITE_GIRLFRIEND] = {Section::Personal, Shape::Hexagon, 0xF7A9C6, 18};
            kinds[RADAR_SPRITE_PROPERTYG] = {Section::Personal, Shape::Hexagon, kGreen, 28};
            kinds[RADAR_SPRITE_PROPERTYR] = {Section::Personal, Shape::Hexagon, 0xF2A59C, 29};
            kinds[RADAR_SPRITE_SAVEGAME] = {Section::Personal, Shape::Hexagon, 0x74DCC8, 32};

            activity(RADAR_SPRITE_BULLDOZER, 66);
            activity(RADAR_SPRITE_RACE, 30);
            activity(RADAR_SPRITE_SCHOOL, 33);
            activity(RADAR_SPRITE_DATEDISCO, 45);
            activity(RADAR_SPRITE_TRUCK, 48);
            activity(RADAR_SPRITE_CASH, 51);
            activity(RADAR_SPRITE_FLAG, 52);
            activity(RADAR_SPRITE_GYM, 53);

            place(RADAR_SPRITE_AMMUGUN, Section::AmmuNation, kPink, 3);
            place(RADAR_SPRITE_EMMETGUN, Section::AmmuNation, kPink, 15);

            place(RADAR_SPRITE_AIRYARD, Section::Vehicles, kPeach, 2);
            place(RADAR_SPRITE_BOATYARD, Section::Vehicles, kPeach, 6);
            place(RADAR_SPRITE_MODGARAGE, Section::Vehicles, kPeach, 24);
            place(RADAR_SPRITE_IMPOUND, Section::Vehicles, kPeach, 57);
            place(RADAR_SPRITE_RUNWAY, Section::Vehicles, kPeach, 65);
            place(RADAR_SPRITE_SPRAY, Section::Vehicles, kPeach, 34);

            place(RADAR_SPRITE_BARBERS, Section::Style, kPink, 4);
            place(RADAR_SPRITE_TATTOO, Section::Style, kPink, 36);
            place(RADAR_SPRITE_TSHIRT, Section::Style, kPink, 42);

            place(RADAR_SPRITE_BURGERSHOT, Section::Food, kPaleBlue, 7);
            place(RADAR_SPRITE_CHICKEN, Section::Food, kPaleBlue, 11);
            place(RADAR_SPRITE_DINER, Section::Food, kPaleBlue, 67);
            place(RADAR_SPRITE_PIZZA, Section::Food, kPaleBlue, 26);
            place(RADAR_SPRITE_DATEDRINK, Section::Food, kPaleBlue, 46);
            place(RADAR_SPRITE_DATEFOOD, Section::Food, kPaleBlue, 47);

            place(RADAR_SPRITE_HOSTPITAL, Section::Services, kWhite, 19);
            place(RADAR_SPRITE_POLICE, Section::Services, kWhite, 27);
            return kinds;
        }();

        // The name of a mark without a sprite tells what kind of thing it is on.
        int NameOfColoredMark(const tRadarTrace& trace)
        {
            switch (trace.m_nBlipType)
            {
            case BLIP_CAR:
            case BLIP_CHAR:
                return trace.m_bFriendly ? 54 : 55; // a friend or a threat
            case BLIP_OBJECT:
                return 50;
            case BLIP_COORD:
                return 49; // the destination
            default:
                return 56; // a point of interest
            }
        }

        std::string LegendText(int number)
        {
            return localization::GameName(std::format("LG_{:02}", number));
        }

        // SA-MP marks everyone and every vehicle nearby in the same way as a mission marks its targets. In a mission
        // they would be friends and threats.
        void DescribeOnline(const tRadarTrace& trace, Blip& blip)
        {
            static constexpr localization::Text kPlayer{"Player", "Joueur", "Spieler", "Giocatore", "Jugador",
                                                        "Гравець", "Игрок", "Jogador", "Oyuncu"};
            static constexpr localization::Text kVehicle{"Vehicle", "Véhicule", "Fahrzeug", "Veicolo", "Vehículo",
                                                         "Транспорт", "Транспорт", "Veículo", "Araç"};
            if (trace.m_nBlipType == BLIP_CHAR)
            {
                blip.name = localization::Tr(kPlayer);
                blip.size = 0.62f;
            }
            else if (trace.m_nBlipType == BLIP_CAR)
            {
                blip.name = localization::Tr(kVehicle);
                blip.size = 0.42f;
            }
        }

        // The game gives its colors as 0xRRGGBBAA. They are made for a small radar, and a little darker than this map.
        Color MarkColor(const tRadarTrace& trace)
        {
            const std::uint32_t rgba = CRadar::GetRadarTraceColour(trace.m_nColour, trace.m_bBright, trace.m_bFriendly);
            return render::Mix(Color::FromHex(rgba >> 8), render::colors::kWhite, 0.15f);
        }

        // The place of someone or something that moves. Nothing if it doesn't exist any more.
        std::optional<CVector> PlaceOfTarget(const tRadarTrace& trace)
        {
            const auto handle = static_cast<int>(trace.m_nEntityHandle);
            switch (trace.m_nBlipType)
            {
            case BLIP_CAR:
                if (CVehicle* vehicle = CPools::GetVehicle(handle))
                {
                    return vehicle->GetPosition();
                }
                return std::nullopt;
            case BLIP_CHAR:
                if (CPed* ped = CPools::GetPed(handle))
                {
                    if (ped->bInVehicle && ped->m_pVehicle)
                    {
                        return ped->m_pVehicle->GetPosition();
                    }
                    CVector place = ped->GetPosition();
                    if (ped->m_pEnex) // inside a building, whose rooms lie high above the map
                    {
                        static_cast<CEntryExit*>(ped->m_pEnex)->GetPositionRelativeToOutsideWorld(place);
                    }
                    return place;
                }
                return std::nullopt;
            case BLIP_OBJECT:
                if (CObject* object = CPools::GetObject(handle))
                {
                    return object->GetPosition();
                }
                return std::nullopt;
            case BLIP_PICKUP:
                if (const int index = CPickups::GetActualPickupIndex(handle); index >= 0)
                {
                    return CPickups::aPickUps[index].GetPosn();
                }
                return std::nullopt;
            case BLIP_SPOTLIGHT:
            {
                constexpr unsigned char kSearchLight = 2; // of the things that a script can own
                if (const int index = CTheScripts::GetActualScriptThingIndex(handle, kSearchLight); index >= 0)
                {
                    return CTheScripts::ScriptSearchLightArray[index].target;
                }
                return std::nullopt;
            }
            default: // a place, a contact point or an airstrip
                return trace.m_vecPos;
            }
        }

        // The rules of the stock map.
        bool IsShown(const tRadarTrace& trace)
        {
            const bool onMap = trace.m_nBlipDisplay == BLIP_DISPLAY_BLIP_ONLY || trace.m_nBlipDisplay == BLIP_DISPLAY_BOTH;
            return trace.m_bInUse && onMap && trace.m_nRadarSprite < RADAR_SPRITE_COUNT &&
                   trace.m_nRadarSprite != RADAR_SPRITE_WAYPOINT &&
                   !(trace.m_nBlipType == BLIP_CONTACTPOINT && CTheScripts::IsPlayerOnAMission());
        }

        // Shops and the like appear when the player has been near, or has seen most of the state. Without the fog
        // nothing on the map is a secret.
        bool IsDiscovered(bool shortRange, const CVector& place)
        {
            constexpr int kMostOfTheState = 80; // of 100 squares
            return !shortRange || !mod_settings::MapFog() || multiplayer::IsActive() ||
                   CTheZones::TotalNumberExploredTerritories > kMostOfTheState ||
                   CTheZones::GetCurrentZoneLockedOrUnlocked(place.x, place.y);
        }

        void Describe(const Kind& kind, int sprite, Blip& blip)
        {
            blip.sprite = sprite;
            blip.section = kind.section;
            blip.shape = kind.shape;
            blip.color = Color::FromHex(kind.color);
            blip.name = LegendText(kind.name);
        }

        // "radar_gas_station" becomes "Gas Station": better than no name for a picture that nobody here knows.
        std::string NameFromFile(std::string_view file)
        {
            if (constexpr std::string_view kPrefix = "radar_"; file.starts_with(kPrefix))
            {
                file.remove_prefix(kPrefix.size());
            }
            std::string name;
            bool starts = true;
            for (const char letter : file)
            {
                if (letter == '_' || letter == '-' || letter == ' ')
                {
                    starts = true;
                    continue;
                }
                if (starts && !name.empty())
                {
                    name += ' ';
                }
                name += starts && letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
                starts = false;
            }
            return name.empty() ? LegendText(56) : name;
        }

        // "radar_Bank.tga" and "bank" both become "bank".
        std::string PictureKey(std::string_view file)
        {
            std::string key;
            for (const char letter : file)
            {
                if (letter == '.')
                {
                    break;
                }
                if (std::isalnum(static_cast<unsigned char>(letter)))
                {
                    key += static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
                }
            }
            if (key.starts_with("radar"))
            {
                key.erase(0, 5);
            }
            return key;
        }

        // A mark with a picture of its own. The pictures of More Radar Icons become signs of the map, drawn like the
        // others: a dark sign on a colored shape, in the section that the stock map would give such a place. Any other
        // picture of a script stays a picture.
        void DescribePicture(const cleo_blips::Mark& mark, Blip& blip)
        {
            using localization::Same;
            using localization::Text;
            struct Known
            {
                std::string_view file;
                Section section;
                Shape shape;
                std::uint32_t color;
                Text name;
            };
            // The pictures of More Radar Icons, in alphabetical order: the sign of each is kMoreRadarSigns plus its place
            // here, and its glyph is the same place in tools/art/more_radar_glyphs.png.
            static constexpr std::array kKnown{
                Known{"radar_bank", Section::Services, Shape::Square, kWhite, Same("Bank")},
                Known{"radar_baseball", Section::Activities, Shape::Crest, kPeriwinkle, Same("Baseball")},
                Known{"radar_basketball", Section::Activities, Shape::Crest, kPeriwinkle, Same("Basketball Court")},
                Known{"radar_bigear", Section::Services, Shape::Square, kWhite, Same("The Big Ear")},
                Known{"radar_building", Section::Services, Shape::Square, kWhite, Same("Office Building")},
                Known{"radar_burglary", Section::Activities, Shape::Crest, kPeriwinkle, Same("Burglary")},
                Known{"radar_campus", Section::Activities, Shape::Crest, kPeriwinkle, Same("Campus")},
                Known{"radar_carbomb", Section::Vehicles, Shape::Square, kPeach, Same("Car Bomb Shop")},
                Known{"radar_casino", Section::Activities, Shape::Crest, kPeriwinkle,
                      {"Casino", "Casino", "Casino", "Casinò", "Casino", "Казино", "Казино", "Cassino", "Kumarhane"}},
                Known{"radar_cemetery", Section::Services, Shape::Square, kWhite, Same("Cemetery")},
                Known{"radar_church", Section::Services, Shape::Square, kWhite, Same("Church")},
                Known{"radar_crane", Section::Activities, Shape::Crest, kPeriwinkle, Same("Construction Site")},
                Known{"radar_cycling", Section::Activities, Shape::Crest, kPeriwinkle, Same("Cycle Race")},
                Known{"radar_datenude", Section::Activities, Shape::Crest, kPeriwinkle,
                      {"Strip Club", "Club de strip-tease", "Stripclub", "Strip club", "Club de striptease",
                       "Стриптиз-клуб", "Стриптиз-клуб", "Clube de strip-tease", "Striptiz Kulübü"}},
                Known{"radar_donuts", Section::Food, Shape::Square, kPaleBlue,
                      {"Donuts", "Donuts", "Donuts", "Ciambelle", "Rosquillas", "Пончики", "Пончики", "Rosquinhas",
                       "Donut Dükkanı"}},
                Known{"radar_factory", Section::Services, Shape::Square, kWhite, Same("Factory")},
                Known{"radar_ferriswheel", Section::Activities, Shape::Crest, kPeriwinkle, Same("Ferris Wheel")},
                Known{"radar_film", Section::Activities, Shape::Crest, kPeriwinkle, Same("Movie Studios")},
                Known{"radar_golf", Section::Activities, Shape::Crest, kPeriwinkle, Same("Golf")},
                Known{"radar_intrack", Section::Activities, Shape::Crest, kPeriwinkle,
                      Same("Inside Track", "Inside Track", "Inside Track", "Inside Track", "At Yarışı")},
                Known{"radar_junkyard", Section::Vehicles, Shape::Square, kPeach, Same("Junkyard")},
                Known{"radar_military", Section::Services, Shape::Square, kWhite, Same("Military Area")},
                Known{"radar_motel", Section::Services, Shape::Square, kWhite, Same("Motel")},
                Known{"radar_plandept", Section::Services, Shape::Square, kWhite, Same("Planning Department")},
                Known{"radar_redneck", Section::Services, Shape::Square, kWhite, Same("Redneck")},
                Known{"radar_sexshop", Section::Style, Shape::Square, kPink, Same("Sex Shop")},
                Known{"radar_store", Section::Food, Shape::Square, kPaleBlue,
                      Same("24/7", "24/7", "24/7", "24/7", "24/7 Market")},
                Known{"radar_studio", Section::Activities, Shape::Crest, kPeriwinkle, Same("Recording Studio")},
                Known{"radar_tennis", Section::Activities, Shape::Crest, kPeriwinkle, Same("Tennis Courts")},
                Known{"radar_train", Section::Vehicles, Shape::Square, kPeach,
                      {"Train Station", "Gare", "Bahnhof", "Stazione", "Estación de tren", "Вокзал", "Вокзал",
                       "Estação de trem", "Tren İstasyonu"}},
                Known{"radar_triathlon", Section::Activities, Shape::Crest, kPeriwinkle, Same("Triathlon")},
            };
            static_assert(static_cast<int>(kKnown.size()) == map_icons::kMoreRadarSignCount);
            // The game may report the name with other capitals, an extension or the prefix: compare the letters only.
            const std::string wanted = PictureKey(mark.textureName);
            const auto known = std::ranges::find_if(kKnown, [&](const Known& entry)
                                                    { return PictureKey(entry.file) == wanted; });
            if (known != kKnown.end())
            {
                blip.sprite = map_icons::kMoreRadarSigns + static_cast<int>(known - kKnown.begin());
                blip.section = known->section;
                blip.shape = known->shape;
                blip.color = Color::FromHex(known->color);
                blip.name = localization::Tr(known->name);
                return;
            }
            blip.picture = mark.texture;
            blip.section = Section::Services;
            blip.shape = Shape::Square;
            blip.color = render::Mix(mark.color, render::colors::kWhite, 0.25f);
            blip.name = NameFromFile(mark.textureName);
        }

        void AddCleoMarks(std::vector<Blip>& blips)
        {
            for (const cleo_blips::Mark& mark : cleo_blips::Read())
            {
                // Without a height it is far below the map, which puts it on the ground.
                constexpr float kOnTheGround = -1000.0f;
                const CVector place{mark.x, mark.y, mark.z.value_or(kOnTheGround)};
                if ((!mark.texture && kKinds[mark.sprite].name == 0) || !IsDiscovered(mark.shortRange, place))
                {
                    continue;
                }
                Blip& blip = blips.emplace_back();
                blip.x = place.x;
                blip.y = place.y;
                blip.z = place.z;
                if (mark.texture)
                {
                    DescribePicture(mark, blip);
                }
                else
                {
                    Describe(kKinds[mark.sprite], mark.sprite, blip);
                }
            }
        }
    }

    bool IsShownWhenFullyZoomedOut(const Blip& blip)
    {
        // Small marks are other players and vehicles of a server; they are not a story.
        if (blip.IsSmall())
        {
            return false;
        }
        if (blip.section == Section::Missions)
        {
            // The turf of the gangs is on the radar of a mission, but it is not one.
            constexpr std::array kTurf{RADAR_SPRITE_GANGB, RADAR_SPRITE_GANGP, RADAR_SPRITE_GANGY, RADAR_SPRITE_GANGN,
                                       RADAR_SPRITE_GANGG};
            return std::ranges::find(kTurf, blip.sprite) == kTurf.end();
        }
        return blip.section == Section::Personal &&
               (blip.sprite == RADAR_SPRITE_PROPERTYG || blip.sprite == RADAR_SPRITE_PROPERTYR);
    }

    std::vector<Blip> Read()
    {
        std::vector<Blip> blips;
        if (CTheScripts::HideAllFrontEndMapBlips || CTheScripts::bPlayerIsOffTheMap)
        {
            return blips;
        }
        for (unsigned int i = 0; i < MAX_RADAR_TRACES; ++i)
        {
            const tRadarTrace& trace = CRadar::ms_RadarTrace[i];
            if (!IsShown(trace))
            {
                continue;
            }
            std::optional<CVector> place = PlaceOfTarget(trace);
            if (!place || !IsDiscovered(trace.m_bShortRange, *place))
            {
                continue;
            }
            if (trace.m_pEntryExit)
            {
                trace.m_pEntryExit->GetPositionRelativeToOutsideWorld(*place);
            }

            Blip& blip = blips.emplace_back();
            blip.x = place->x;
            blip.y = place->y;
            blip.z = place->z;
            const Kind& kind = kKinds[trace.m_nRadarSprite];
            if (kind.name != 0)
            {
                Describe(kind, trace.m_nRadarSprite, blip);
            }
            else
            {
                blip.shape = Shape::Diamond;
                blip.color = MarkColor(trace);
                blip.name = LegendText(NameOfColoredMark(trace));
                if (multiplayer::IsActive())
                {
                    DescribeOnline(trace, blip);
                }
            }
        }
        AddCleoMarks(blips);
        // What a mission wants comes before everything else, and the small marks come last.
        std::ranges::stable_sort(blips, {}, [](const Blip& blip)
                                 {
                                     const bool colorOnly = blip.sprite == 0 && !blip.picture;
                                     return std::tuple(blip.IsSmall(), !colorOnly, blip.section);
                                 });
        return blips;
    }
}
