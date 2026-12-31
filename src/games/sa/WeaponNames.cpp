#include "games/sa/WeaponNames.h"

#include <plugin.h>
#include <eWeaponType.h>

#include <algorithm>
#include <array>

namespace parallax::sa::weapon_names
{
    namespace
    {
        using localization::Same;
        using localization::Text;

        struct Name
        {
            int type;
            Text text;
        };

        constexpr Text kToy{"Toy", "Jouet", "Spielzeug", "Giocattolo", "Juguete", "Іграшка", "Игрушка", "Brinquedo",
                            "Oyuncak"};
        constexpr Text kExplosives{"Satchel Charges", "Charges explosives", "Haftladungen", "Cariche esplosive",
                                   "Cargas explosivas", "Вибухівка", "Взрывчатка", "Explosivos", "Patlayıcı Çanta"};

        constexpr std::array kNames{
            Name{WEAPONTYPE_UNARMED, {"None", "Aucune", "Keine", "Nessuna", "Ninguna", "Немає", "Нет", "Nenhuma",
                                      "Yok"}},
            Name{WEAPONTYPE_BRASSKNUCKLE, {"Brass Knuckles", "Poing américain", "Schlagring", "Tirapugni", "Puño americano",
                                       "Кастет", "Кастет", "Soco-inglês", "Muşta"}},
            Name{WEAPONTYPE_GOLFCLUB, {"Golf Club", "Club de golf", "Golfschläger", "Mazza da golf", "Palo de golf",
                                   "Ключка для гольфу", "Клюшка для гольфа", "Taco de golfe", "Golf Sopası"}},
            Name{WEAPONTYPE_NIGHTSTICK, {"Nightstick", "Matraque", "Schlagstock", "Manganello", "Porra", "Кийок", "Дубинка",
                                     "Cassetete", "Cop"}},
            Name{WEAPONTYPE_KNIFE, {"Knife", "Couteau", "Messer", "Coltello", "Cuchillo", "Ніж", "Нож", "Faca",
                                    "Bıçak"}},
            Name{WEAPONTYPE_BASEBALLBAT, {"Baseball Bat", "Batte de baseball", "Baseballschläger", "Mazza da baseball",
                                      "Bate de béisbol", "Бейсбольна бита", "Бейсбольная бита", "Taco de beisebol",
                                          "Beyzbol Sopası"}},
            Name{WEAPONTYPE_SHOVEL, {"Shovel", "Pelle", "Schaufel", "Pala", "Pala", "Лопата", "Лопата", "Pá", "Kürek"}},
            Name{WEAPONTYPE_POOLCUE, {"Pool Cue", "Queue de billard", "Billardqueue", "Stecca da biliardo", "Taco de billar",
                                  "Більярдний кий", "Бильярдный кий", "Taco de sinuca", "Bilardo Istakası"}},
            Name{WEAPONTYPE_KATANA, Same("Katana", "Катана", "Катана")},
            Name{WEAPONTYPE_CHAINSAW, {"Chainsaw", "Tronçonneuse", "Kettensäge", "Motosega", "Motosierra", "Бензопила", "Бензопила",
                                   "Motosserra", "Motorlu Testere"}},
            Name{WEAPONTYPE_DILDO1, kToy},
            Name{WEAPONTYPE_DILDO2, kToy},
            Name{WEAPONTYPE_VIBE1, kToy},
            Name{WEAPONTYPE_VIBE2, kToy},
            Name{WEAPONTYPE_FLOWERS, {"Flowers", "Fleurs", "Blumen", "Fiori", "Flores", "Квіти", "Цветы", "Flores",
                                      "Çiçekler"}},
            Name{WEAPONTYPE_CANE, {"Cane", "Canne", "Gehstock", "Bastone", "Bastón", "Тростина", "Трость", "Bengala",
                                   "Baston"}},
            Name{WEAPONTYPE_GRENADE, {"Grenades", "Grenades", "Granaten", "Granate", "Granadas", "Гранати", "Гранаты", "Granadas",
                                      "El Bombası"}},
            Name{WEAPONTYPE_TEARGAS, {"Tear Gas", "Gaz lacrymogène", "Tränengas", "Gas lacrimogeno", "Gas lacrimógeno",
                                  "Сльозогінний газ", "Слезоточивый газ", "Gás lacrimogêneo", "Göz Yaşartıcı Gaz"}},
            Name{WEAPONTYPE_MOLOTOV, {"Molotov Cocktails", "Cocktails Molotov", "Molotowcocktails", "Bottiglie Molotov",
                                  "Cócteles molotov", "Коктейлі Молотова", "Коктейли Молотова", "Coquetéis molotov",
                                      "Molotof Kokteyli"}},
            Name{WEAPONTYPE_PISTOL, {"Pistol", "Pistolet", "Pistole", "Pistola", "Pistola", "Пістолет", "Пистолет", "Pistola",
                                     "Tabanca"}},
            Name{WEAPONTYPE_PISTOL_SILENCED, {"Silenced Pistol", "Pistolet à silencieux", "Pistole mit Schalldämpfer",
                                          "Pistola silenziata", "Pistola con silenciador", "Пістолет із глушником",
                                          "Пистолет с глушителем", "Pistola com silenciador", "Susturuculu Tabanca"}},
            Name{WEAPONTYPE_DESERT_EAGLE, Same("Desert Eagle")},
            Name{WEAPONTYPE_SHOTGUN, {"Shotgun", "Fusil à pompe", "Schrotflinte", "Fucile a pompa", "Escopeta", "Дробовик",
                                  "Дробовик", "Escopeta", "Pompalı Tüfek"}},
            Name{WEAPONTYPE_SAWNOFF, {"Sawn-off Shotgun", "Canon scié", "Abgesägte Schrotflinte", "Fucile a canne mozze",
                                          "Escopeta recortada", "Обріз", "Обрез", "Escopeta serrada",
                                      "Kısa Namlu Pompalı"}},
            Name{WEAPONTYPE_SPAS12, {"Combat Shotgun", "Fusil de combat", "Kampfschrotflinte", "Fucile da combattimento",
                                         "Escopeta de combate", "Бойовий дробовик", "Боевой дробовик", "Escopeta de combate",
                                     "Savaş Pompalısı"}},
            Name{WEAPONTYPE_MICRO_UZI, Same("Micro Uzi", "Мікро-Узі", "Микро-Узи")},
            Name{WEAPONTYPE_MP5, Same("MP5")},
            Name{WEAPONTYPE_AK47, Same("AK-47")},
            Name{WEAPONTYPE_M4, Same("M4")},
            Name{WEAPONTYPE_TEC9, Same("Tec-9")},
            Name{WEAPONTYPE_COUNTRYRIFLE, {"Country Rifle", "Fusil de chasse", "Jagdgewehr", "Fucile da caccia", "Rifle de caza",
                                       "Мисливська рушниця", "Охотничье ружьё", "Rifle de caça", "Av Tüfeği"}},
            Name{WEAPONTYPE_SNIPERRIFLE, {"Sniper Rifle", "Fusil de précision", "Scharfschützengewehr", "Fucile di precisione",
                                      "Rifle de francotirador", "Снайперська гвинтівка", "Снайперская винтовка",
                                      "Rifle de precisão", "Keskin Nişancı Tüfeği"}},
            Name{WEAPONTYPE_RLAUNCHER, {"Rocket Launcher", "Lance-roquettes", "Raketenwerfer", "Lanciarazzi", "Lanzacohetes",
                                    "Гранатомет", "Гранатомёт", "Lança-foguetes", "Roketatar"}},
            Name{WEAPONTYPE_RLAUNCHER_HS, {"Missile Launcher", "Lance-missiles", "Lenkraketenwerfer", "Lanciamissili",
                                       "Lanzamisiles", "Самонавідні ракети", "Самонаводящиеся ракеты", "Lança-mísseis",
                                           "Güdümlü Füzeatar"}},
            Name{WEAPONTYPE_FTHROWER, {"Flamethrower", "Lance-flammes", "Flammenwerfer", "Lanciafiamme", "Lanzallamas", "Вогнемет",
                                   "Огнемёт", "Lança-chamas", "Alev Silahı"}},
            Name{WEAPONTYPE_MINIGUN, Same("Minigun", "Мініган", "Миниган")},
            Name{WEAPONTYPE_SATCHEL_CHARGE, kExplosives},
            Name{WEAPONTYPE_DETONATOR, kExplosives},
            Name{WEAPONTYPE_SPRAYCAN, {"Spray Can", "Bombe de peinture", "Sprühdose", "Bomboletta spray", "Bote de espray",
                                   "Балончик із фарбою", "Баллончик с краской", "Lata de spray", "Sprey Boya"}},
            Name{WEAPONTYPE_EXTINGUISHER, {"Fire Extinguisher", "Extincteur", "Feuerlöscher", "Estintore", "Extintor",
                                       "Вогнегасник", "Огнетушитель", "Extintor", "Yangın Söndürücü"}},
            Name{WEAPONTYPE_CAMERA, {"Camera", "Appareil photo", "Kamera", "Macchina fotografica", "Cámara", "Фотоапарат",
                                 "Фотоаппарат", "Câmera", "Fotoğraf Makinesi"}},
            Name{WEAPONTYPE_NIGHTVISION, {"Night Vision", "Vision nocturne", "Nachtsichtgerät", "Visore notturno",
                                      "Visión nocturna", "Прилад нічного бачення", "Прибор ночного видения", "Visão noturna",
                                          "Gece Görüşü"}},
            Name{WEAPONTYPE_INFRARED, {"Thermal Goggles", "Lunettes thermiques", "Wärmebildgerät", "Visore termico",
                                   "Visión térmica", "Тепловізор", "Тепловизор", "Visão térmica", "Termal Gözlük"}},
            Name{WEAPONTYPE_PARACHUTE, {"Parachute", "Parachute", "Fallschirm", "Paracadute", "Paracaídas", "Парашут", "Парашют",
                                    "Paraquedas", "Paraşüt"}},
        };
    }

    const Text& Of(int type)
    {
        static constexpr Text kNone;
        const auto found = std::ranges::find(kNames, type, &Name::type);
        return found != kNames.end() ? found->text : kNone;
    }
}
