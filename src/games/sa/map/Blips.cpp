#include "games/sa/map/Blips.h"

#include <plugin.h>
#include <CEntryExit.h>
#include <CPickups.h>
#include <CPools.h>
#include <CRadar.h>
#include <CTheScripts.h>
#include <CTheZones.h>
#include <CWorld.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <tuple>

#include "games/sa/Localization.h"
#include "games/sa/ModSettings.h"
#include "games/sa/Multiplayer.h"
#include "games/sa/map/MoreRadarIcons.h"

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
            bool shopLike = false;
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
            kinds[RADAR_SPRITE_DATEDISCO].shopLike = true; // clubs hide from afar as the bars and restaurants do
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

        // The pictures of More Radar Icons, by the name of their texture. The map draws them as its own marks: a sign
        // on a shape, in the color of their part of the index. Which sign fits which picture is a choice made here.
        // The index shows the label, or the texture's own name where there is none.
        struct PictureKind
        {
            const char* texture;
            const char* label;
            Section section;
            Shape shape;
            std::uint32_t color;
            int sign; // a radar sprite of the game, or one of the map's own
            bool shopLike = false;
        };

        constexpr PictureKind kPlainPlace{"", nullptr, Section::Services, Shape::Square, kWhite, map_icons::kPin};

        constexpr std::array kPictureKinds{
            PictureKind{"radar_datenude", "Strip Club", Section::Activities, Shape::Crest, kPeriwinkle,
                        RADAR_SPRITE_DATEDISCO, true},
            PictureKind{"radar_donuts", "Donut Shop", Section::Food, Shape::Square, kPaleBlue, map_icons::kDonut},
            PictureKind{"radar_store", "24/7", Section::Food, Shape::Square, kPaleBlue, map_icons::kTwentyFourSeven},
            PictureKind{"radar_train", "Train Station", Section::Vehicles, Shape::Square, kPeach, map_icons::kTrain},
            PictureKind{"radar_intrack", "Horse Betting", Section::Activities, Shape::Crest, kPeriwinkle,
                        RADAR_SPRITE_CASH},
            PictureKind{"radar_casino", "Casino", Section::Activities, Shape::Crest, kPeriwinkle,
                        RADAR_SPRITE_MAFIACASINO},
            PictureKind{"radar_sexshop", "Sex Shop", Section::Style, Shape::Square, kPink, RADAR_SPRITE_GIRLFRIEND},
            PictureKind{"radar_carbomb", "Car Bomb", Section::Services, Shape::Square, kWhite, RADAR_SPRITE_FIRE},
            PictureKind{"radar_motel", "Motel", Section::Personal, Shape::Hexagon, kGreen, RADAR_SPRITE_PROPERTYG},
            PictureKind{"radar_building", "Building", Section::Services, Shape::Square, kWhite, map_icons::kPin},
            PictureKind{"radar_plandept", "Planning Department", Section::Services, Shape::Square, kWhite,
                        map_icons::kBook},
            PictureKind{"radar_triathlon", "Triathlon", Section::Activities, Shape::Crest, kPeriwinkle, RADAR_SPRITE_RACE},
            PictureKind{"radar_cycling", "Cycle Race", Section::Activities, Shape::Crest, kPeriwinkle, RADAR_SPRITE_RACE},
            PictureKind{"radar_factory", "Factory", Section::Services, Shape::Square, kWhite, map_icons::kPin},
            PictureKind{"radar_military", "Military Base", Section::Services, Shape::Square, kWhite, map_icons::kMilitary},
            PictureKind{"radar_film", "Movie Studio", Section::Activities, Shape::Crest, kPeriwinkle,
                        map_icons::kClapperboard},
            PictureKind{"radar_burglary", "Burglary", Section::Missions, Shape::Octagon, kGold, RADAR_SPRITE_QMARK},
            PictureKind{"radar_studio", "Film Studio", Section::Activities, Shape::Crest, kPeriwinkle,
                        map_icons::kClapperboard},
            PictureKind{"radar_basketball", "Basketball Court", Section::Activities, Shape::Crest, kPeriwinkle,
                        map_icons::kBasketball},
        };

        PictureKind PictureKindOf(const std::string& texture)
        {
            const auto found = std::ranges::find_if(kPictureKinds, [&](const PictureKind& kind)
                                                    { return _stricmp(kind.texture, texture.c_str()) == 0; });
            return found != kPictureKinds.end() ? *found : kPlainPlace;
        }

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
                                                        "Гравець", "Игрок", "Jogador"};
            static constexpr localization::Text kVehicle{"Vehicle", "Véhicule", "Fahrzeug", "Veicolo", "Vehículo",
                                                         "Транспорт", "Транспорт", "Veículo"};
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
        bool IsDiscovered(const tRadarTrace& trace, const CVector& place)
        {
            constexpr int kMostOfTheState = 80; // of 100 squares
            return !trace.m_bShortRange || !mod_settings::MapFog() || multiplayer::IsActive() ||
                   CTheZones::TotalNumberExploredTerritories > kMostOfTheState ||
                   CTheZones::GetCurrentZoneLockedOrUnlocked(place.x, place.y);
        }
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
            if (!place || !IsDiscovered(trace, *place))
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
            blip.overview = trace.m_nRadarSprite == RADAR_SPRITE_SAVEGAME;
            if (kind.name != 0)
            {
                blip.sprite = trace.m_nRadarSprite;
                blip.section = kind.section;
                blip.shape = kind.shape;
                blip.color = Color::FromHex(kind.color);
                blip.shopLike = kind.shopLike;
                blip.name = LegendText(kind.name);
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
        // The places of More Radar Icons. The mod gives no height, so the ground at the place is taken.
        for (more_radar_icons::Place& place : more_radar_icons::Read())
        {
            Blip blip;
            blip.x = place.x;
            blip.y = place.y;
            blip.z = CWorld::FindGroundZFor3DCoord(place.x, place.y, 1000.0f, nullptr, nullptr);
            blip.section = Section::Services;
            blip.shape = Shape::Square;
            blip.color = Color::FromHex(kWhite);
            blip.name = place.name.empty() ? LegendText(56) : std::move(place.name);
            blip.overview = place.sprite == RADAR_SPRITE_SAVEGAME;
            if (place.picture)
            {
                const PictureKind picture = PictureKindOf(blip.name);
                blip.sprite = picture.sign;
                blip.section = picture.section;
                blip.shape = picture.shape;
                blip.color = Color::FromHex(picture.color);
                blip.shopLike = picture.shopLike;
                if (picture.label)
                {
                    blip.name = picture.label;
                }
            }
            else if (place.sprite > 0 && place.sprite < RADAR_SPRITE_COUNT && kKinds[place.sprite].name != 0)
            {
                const Kind& kind = kKinds[place.sprite];
                blip.sprite = place.sprite;
                blip.section = kind.section;
                blip.shape = kind.shape;
                blip.color = Color::FromHex(kind.color);
                blip.shopLike = kind.shopLike;
                blip.name = LegendText(kind.name);
            }
            blips.push_back(std::move(blip));
        }
        // What a mission wants comes before everything else, and the small marks come last.
        std::ranges::stable_sort(blips, {}, [](const Blip& blip)
                                 { return std::tuple(blip.IsSmall(), blip.sprite != 0, blip.section); });
        return blips;
    }
}
