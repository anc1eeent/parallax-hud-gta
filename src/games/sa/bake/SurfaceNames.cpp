#include "games/sa/bake/SurfaceNames.h"

#include <vector>

#include "core/bake/Pattern.h"

namespace parallax::sa::baker
{
    namespace
    {
        using parallax::bake::Pattern;

        struct Rule
        {
            Surface surface;
            Pattern names;
        };

        // The first rule that fits wins, so the exceptions come before the usual names.
        const std::vector<Rule>& Rules()
        {
            static const std::vector<Rule> rules{
                {Surface::Nothing, Pattern(
                    R"(roadsign|redwood|_bark|telewire|powerline|^wire|cable(?!car)|tree|bush|leaf|leaves|foliage|)"
                    R"(palm|fern|ivy|hedge(?!r)|(?<!forestfloor)branch|plant(?!er|.*floor)|flower|shadow|shad_|)"
                    R"(corona|neon|glow|litter|rubbish|newspaper|bird|smoke|cloud|crackedground|roucghstone|cypress|)"
                    R"(pinelo|elm_|_oak|cedar|weed|grass_dry_|txgrass|kbtree|^veg_|agave|fuzzy|skidmark|carpark_line|)"
                    R"(dtcparklines|lacarparkmuckt|bunting|ahoodfence|compfence|neatwoodfence|fencewht|pinkfence|)"
                    R"(poshfence|lasjmfence|fence_iron|upt_fence|a51_handrail|des_rails|fence_64|fencekb|ws_railing|)"
                    R"(woodrails|handrail|glass_fence|pierfence|meshfence|griddyfence|vegasfence|_woodfence|)"
                    R"(barnfence|graveydfence|plasfence|screenedfence)")},
                {Surface::Wall, Pattern(
                    R"(skywin|^trail_|was_scrpyd_(wall|fence|shack|baler)|scaffold|woodenscreen|capitol|fredwall|)"
                    R"(dirtringtex|facmetal|asandockw|hngr|hangar(?!.*floor))")},
                {Surface::Tarmac, Pattern(
                    R"(snpdwargrn1|ws_whitestripe|^white$)")},
                {Surface::Dirt, Pattern(
                    R"(des_roadedge)")},
                {Surface::Pavement, Pattern(
                    R"(tenniscourt|vgs_shopwall01|hseconcblend|aarprt8las|monobloc|driveway|smear_cement|stonesand|)"
                    R"(concreteground|greyground|skategrnd|pier\d*_ground|walkway)")},
                {Surface::Water, Pattern(
                    R"((?<!brdwalk)water(?!tank|tower|proof|_cool)|swimpoolbtm|bevpool|fountain_w|^seabed$|jacuzzi)")},
                {Surface::Rail, Pattern(
                    R"(traintrax|railtrack|train_?track|tramline|traingravel|trackgravel|sleepers|rail(way)?_?trac)")},
                {Surface::Roof, Pattern(
                    R"(roof|shingle|rooftar|rooftile|tiles?_?roof|slates?(_|$|\d))")},
                {Surface::Tarmac, Pattern(
                    R"((^|_)tar_|tarmac|asphalt|road(?!side|sign|grass)|hiway|highway|freeway|frwy|freew|crossing|)"
                    R"(junction|carpark|parking|runway|carlot|1line|2line|dt_road|craproad|backalley|alley(?!.*wall)|)"
                    R"(cos_hi|slipway|tardor|speedway|racetrack|helipad|heliconcrete|pit_|sjmcargr|tarm|wsc?arpark|)"
                    R"(_strip_|lacarpark)")},
                {Surface::Sand, Pattern(
                    R"((?<!paveb)sand(?!stone|y$)|beach|ripplsand|wetdryblend)")},
                {Surface::Crop, Pattern(
                    R"(crop(?!lod)|corn_|wheat|farmfield|plough|mudcorner)")},
                {Surface::Rock, Pattern(
                    R"(hllblf|lasclifface|(?<!f)rock(?!.*(concrete|wall_house))|mountrock|cliff|mountainskree|cst_|)"
                    R"(stonesgrass|boulder|redclif|canyon|scree|stones256|desertstones|sw_stones|^stones|mountrock|)"
                    R"(rocky|geyser)")},
                {Surface::Grass, Pattern(
                    R"(brngrss|grifnew|sandstonemixb|sf_garden|sjmhoodlawn|hillpaw|grass|lawn|forestfloor|golf_|)"
                    R"(fairway|turf|green(?!house|glass|wall|wood|metal|paint|shop|build)|astro|yard(?!.*wall)|moss|)"
                    R"(field|football|baseball|pitch)")},
                {Surface::Dirt, Pattern(
                    R"(obhilltex|motocross|sfngrssdrt|quarryrd|dirt(?!y)|mud|earth|soil|scrub|gravel|)"
                    R"(ground(?!.*wall)|grnd|clay|dusty?_|desgr|scrpyd|scrapyard|bow_church|farmtrack|trail(?!er)|)"
                    R"(mounttrail|ashes|dustcon)")},
                {Surface::Pavement, Pattern(
                    R"(pave|dirtypave|brdwalk|sea_?wall|crazy|sidewalk|side_?walk|snpedtest|slab|plaza|concrete|)"
                    R"(conc_|_conc|concret|flagstone|cobble|kerb|curb|patio|paving|stormdrain|sidelatino|hexagon|)"
                    R"(dockpave|sanpedock|pierplank|boardwalk|floortile|stationfloor|plazatile|tilealley|)"
                    R"(steps?(_|$|\d)|stairs?|crazy|block(?!.*wall)|dam_conc|sub_pen)")},
            };
            return rules;
        }
    }

    Surface SurfaceOf(std::string_view texture)
    {
        for (const Rule& rule : Rules())
        {
            if (rule.names.IsIn(texture))
            {
                return rule.surface;
            }
        }
        return Surface::Wall;
    }

    bool IsPatternOfBars(std::string_view texture)
    {
        static const Pattern bars(
            R"(goldengate|pylon|girder|crossbeam|strut|radiomast|conv_belt|byframe|bonyrd|helipad_|dukbrid|)"
            R"(metalwalk|crain|dish|derrick|genbeam|castiron|trellis|truss|piermetal|elepylon|macbrij|ferris|)"
            R"(mast|gantry|sl_rustyrail|metalgate1|bytower|satlight|oldpainted|steel256128|cranerail|alumplat64)");
        return bars.IsIn(texture);
    }
}
