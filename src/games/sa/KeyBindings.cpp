#include "games/sa/KeyBindings.h"

#include <plugin.h>
#include <CControllerConfigManager.h>
#include <CMenuManager.h>
#include <CPad.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <vector>

#include "core/Log.h"
#include "core/Module.h"
#include "core/SafeFile.h"

namespace parallax::sa::key_bindings
{
    namespace
    {
        using localization::Same;
        using localization::Text;
        using localization::Tr;
        using nlohmann::json;

        constexpr int kActionCount = 59;

        // Actions that plugin-sdk's list doesn't name, or names after something else.
        constexpr int kTrackSkip = 28;                 // VEHICLE_RADIO_TRACK_SKIP
        constexpr int kWalk = SNEAK_ABOUT;             // PED_WALK
        constexpr int kAction = PED_ANSWER_PHONE;      // the "Action" key of the stock page
        constexpr int kSecondFire = VEHICLE_FIREWEAPON_ALT;

        // --- Situations -------------------------------------------------------------------------------

        constexpr Text kForward{"Forward", "Avancer", "Vorwärts", "Avanti", "Avanzar", "Уперед", "Вперёд", "Frente",
                                "İleri"};
        constexpr Text kBack{"Back", "Reculer", "Rückwärts", "Indietro", "Retroceder", "Назад", "Назад", "Trás",
                             "Geri"};
        constexpr Text kLeft{"Left", "Gauche", "Links", "Sinistra", "Izquierda", "Ліворуч", "Влево", "Esquerda", "Sol"};
        constexpr Text kRight{"Right", "Droite", "Rechts", "Destra", "Derecha", "Праворуч", "Вправо", "Direita", "Sağ"};
        constexpr Text kSprint{"Sprint", "Sprinter", "Sprinten", "Corri", "Esprintar", "Біг", "Бег", "Correr", "Koş"};
        constexpr Text kCrouch{"Crouch", "S'accroupir", "Ducken", "Accovacciati", "Agacharse", "Присісти",
                               "Присесть", "Agachar", "Çömel"};
        constexpr Text kAttack{"Attack", "Attaquer", "Angreifen", "Attacca", "Atacar", "Атака", "Атака", "Atacar",
                               "Saldır"};
        constexpr Text kAim{"Aim", "Viser", "Zielen", "Mira", "Apuntar", "Прицілитися", "Прицелиться", "Mirar",
                            "Nişan Al"};
        constexpr Text kNextWeapon{"Next Weapon", "Arme suivante", "Nächste Waffe", "Arma successiva",
                                   "Arma siguiente", "Наступна зброя", "Следующее оружие", "Próxima arma",
                                   "Sonraki Silah"};
        constexpr Text kPreviousWeapon{"Previous Weapon", "Arme précédente", "Vorige Waffe", "Arma precedente",
                                       "Arma anterior", "Попередня зброя", "Предыдущее оружие", "Arma anterior",
                                       "Önceki Silah"};
        constexpr Text kLookBehind{"Look Behind", "Regarder derrière", "Zurückschauen", "Guarda dietro", "Mirar atrás",
                                   "Озирнутися", "Оглянуться", "Olhar para trás", "Arkaya Bak"};
        constexpr Text kLookLeft{"Look Left", "Regarder à gauche", "Nach links sehen", "Guarda a sinistra",
                                 "Mirar a la izquierda", "Погляд ліворуч", "Взгляд влево", "Olhar para a esquerda",
                                 "Sola Bak"};
        constexpr Text kLookRight{"Look Right", "Regarder à droite", "Nach rechts sehen", "Guarda a destra",
                                  "Mirar a la derecha", "Погляд праворуч", "Взгляд вправо", "Olhar para a direita",
                                  "Sağa Bak"};
        constexpr Text kCamera{"Change Camera", "Changer de caméra", "Kamera wechseln", "Cambia visuale",
                               "Cambiar cámara", "Змінити камеру", "Сменить камеру", "Mudar câmera", "Kamera Değiştir"};
        constexpr Text kMouseLook{"Look With Mouse", "Vue à la souris", "Mit Maus umsehen", "Guarda col mouse",
                                  "Mirar con el ratón", "Огляд мишею", "Обзор мышью", "Olhar com o mouse",
                                  "Fare ile Bak"};
        constexpr Text kSteerLeft{"Steer Left", "Tourner à gauche", "Nach links lenken", "Sterza a sinistra",
                                  "Girar a la izquierda", "Кермо ліворуч", "Руль влево", "Virar à esquerda",
                                  "Sola Dön"};
        constexpr Text kSteerRight{"Steer Right", "Tourner à droite", "Nach rechts lenken", "Sterza a destra",
                                   "Girar a la derecha", "Кермо праворуч", "Руль вправо", "Virar à direita",
                                   "Sağa Dön"};
        constexpr Text kBrake{"Brake / Reverse", "Freiner / Reculer", "Bremsen / Rückwärts", "Freno / Retromarcia",
                              "Frenar / Atrás", "Гальма / Назад", "Тормоз / Назад", "Frear / Ré", "Fren / Geri"};
        constexpr Text kLeanForward{"Lean Forward", "Se pencher en avant", "Nach vorn lehnen", "Inclina avanti",
                                    "Inclinarse adelante", "Нахил уперед", "Наклон вперёд", "Inclinar para a frente",
                                    "Öne Eğil"};
        constexpr Text kLeanBack{"Lean Back", "Se pencher en arrière", "Nach hinten lehnen", "Inclina indietro",
                                 "Inclinarse atrás", "Нахил назад", "Наклон назад", "Inclinar para trás",
                                 "Arkaya Yaslan"};

        constexpr Text kMovementTitle{"MOVEMENT", "DÉPLACEMENT", "BEWEGUNG", "MOVIMENTO", "MOVIMIENTO", "РУХ",
                                      "ДВИЖЕНИЕ", "MOVIMENTO", "HAREKET"};
        constexpr Text kActionsTitle{"ACTIONS", "ACTIONS", "AKTIONEN", "AZIONI", "ACCIONES", "ДІЇ", "ДЕЙСТВИЯ",
                                     "AÇÕES", "EYLEMLER"};
        constexpr Text kCombatTitle{"COMBAT", "COMBAT", "KAMPF", "COMBATTIMENTO", "COMBATE", "БІЙ", "БОЙ", "COMBATE",
                                    "ÇATIŞMA"};
        constexpr Text kCameraTitle{"CAMERA", "CAMÉRA", "KAMERA", "VISUALE", "CÁMARA", "КАМЕРА", "КАМЕРА", "CÂMERA",
                                    "KAMERA"};

        constexpr std::array kFootMovement{
            Line{kForward, GO_FORWARD},
            Line{kBack, GO_BACK},
            Line{kLeft, GO_LEFT},
            Line{kRight, GO_RIGHT},
            Line{kSprint, PED_SPRINT},
            Line{{"Walk", "Marcher", "Gehen", "Cammina", "Caminar", "Йти", "Идти", "Andar", "Yürü"}, kWalk},
            Line{{"Jump / Climb", "Sauter / Grimper", "Springen / Klettern", "Salta / Arrampicati", "Saltar / Trepar",
                  "Стрибок / Залізти", "Прыжок / Залезть", "Pular / Escalar", "Zıpla / Tırman"},
                 PED_JUMPING},
            Line{kCrouch, PED_DUCK},
        };
        constexpr std::array kFootActions{
            Line{{"Enter Vehicle", "Monter en véhicule", "Einsteigen", "Sali sul veicolo", "Subir al vehículo",
                  "Сісти в машину", "Сесть в машину", "Entrar no veículo", "Araca Bin"},
                 VEHICLE_ENTER_EXIT},
            Line{{"Action / Phone", "Action / Téléphone", "Aktion / Telefon", "Azione / Telefono", "Acción / Teléfono",
                  "Дія / Телефон", "Действие / Телефон", "Ação / Telefone", "Eylem / Telefon"},
                 kAction},
            Line{{"Answer Yes", "Répondre oui", "Ja sagen", "Rispondi sì", "Responder sí", "Відповісти «так»",
                  "Ответить «да»", "Responder sim", "Evet De"}, CONVERSATION_YES},
            Line{{"Answer No", "Répondre non", "Nein sagen", "Rispondi no", "Responder no", "Відповісти «ні»",
                  "Ответить «нет»", "Responder não", "Hayır De"}, CONVERSATION_NO},
            Line{{"Gang: Follow", "Gang : suivre", "Gang: folgen", "Gang: seguimi", "Banda: seguir",
                  "Банда: за мною", "Банда: за мной", "Gangue: seguir", "Çete: Takip Et"},
                 GROUP_CONTROL_FWD},
            Line{{"Gang: Wait", "Gang : attendre", "Gang: warten", "Gang: aspetta", "Banda: esperar",
                  "Банда: чекати", "Банда: ждать", "Gangue: esperar", "Çete: Bekle"},
                 GROUP_CONTROL_BWD},
            Line{kLookBehind, PED_LOOKBEHIND},
            Line{kCamera, CAMERA_CHANGE_VIEW_ALL_SITUATIONS},
        };
        constexpr std::array kFootCombat{
            Line{kAttack, PED_FIREWEAPON},
            Line{kAim, PED_LOCK_TARGET},
            Line{kNextWeapon, PED_CYCLE_WEAPON_RIGHT},
            Line{kPreviousWeapon, PED_CYCLE_WEAPON_LEFT},
        };
        constexpr std::array kFootBlocks{
            Block{Group::Movement, kMovementTitle, kFootMovement, 0},
            Block{Group::Actions, kActionsTitle, kFootActions, 1},
            Block{Group::Combat, kCombatTitle, kFootCombat, 2},
        };

        constexpr std::array kAimMovement{
            Line{kForward, GO_FORWARD},
            Line{kBack, GO_BACK},
            Line{kLeft, GO_LEFT},
            Line{kRight, GO_RIGHT},
            Line{kCrouch, PED_DUCK},
            Line{{"Roll (Crouched)", "Roulade (accroupi)", "Rolle (geduckt)", "Rotola (accovacciato)",
                  "Rodar (agachado)", "Перекид (присівши)", "Перекат (присев)", "Rolar (agachado)",
                  "Yuvarlan (Çömelik)"},
                 PED_JUMPING},
        };
        constexpr std::array kAimCamera{
            Line{{"Scope: Zoom In", "Lunette : zoom +", "Zielfernrohr: näher", "Mirino: zoom +", "Mira: acercar",
                  "Приціл: ближче", "Прицел: ближе", "Mira: aproximar", "Dürbün: Yakınlaştır"},
                 PED_SNIPER_ZOOM_IN},
            Line{{"Scope: Zoom Out", "Lunette : zoom -", "Zielfernrohr: weiter", "Mirino: zoom -", "Mira: alejar",
                  "Приціл: далі", "Прицел: дальше", "Mira: afastar", "Dürbün: Uzaklaştır"},
                 PED_SNIPER_ZOOM_OUT},
        };
        constexpr std::array kAimCombat{
            Line{kAim, PED_LOCK_TARGET},
            Line{{"Fire", "Tirer", "Schießen", "Spara", "Disparar", "Стріляти", "Стрелять", "Atirar",
                  "Ateş Et"}, PED_FIREWEAPON},
            Line{kNextWeapon, PED_CYCLE_WEAPON_RIGHT},
            Line{kPreviousWeapon, PED_CYCLE_WEAPON_LEFT},
        };
        constexpr std::array kAimBlocks{
            Block{Group::Movement, kMovementTitle, kAimMovement, 0},
            Block{Group::Actions, kCameraTitle, kAimCamera, 1},
            Block{Group::Combat, kCombatTitle, kAimCombat, 2},
        };

        constexpr std::array kMeleeMovement{
            Line{kForward, GO_FORWARD}, Line{kBack, GO_BACK},       Line{kLeft, GO_LEFT},
            Line{kRight, GO_RIGHT},     Line{kSprint, PED_SPRINT},
        };
        constexpr std::array kMeleeCombat{
            Line{{"Attack", "Frapper", "Schlagen", "Colpisci", "Golpear", "Удар", "Удар", "Atacar",
                  "Vur"}, PED_FIREWEAPON},
            Line{{"Lock On", "Verrouiller la cible", "Ziel erfassen", "Aggancia bersaglio", "Fijar objetivo",
                  "Взяти на приціл", "Захват цели", "Travar mira", "Hedefe Kilitlen"},
                 PED_LOCK_TARGET},
            Line{{"Special Attack", "Attaque spéciale", "Spezialangriff", "Attacco speciale", "Ataque especial",
                  "Особливий удар", "Особый удар", "Ataque especial", "Özel Saldırı"},
                 VEHICLE_ENTER_EXIT},
            Line{{"Block", "Parer", "Blocken", "Para", "Bloquear", "Блок", "Блок", "Bloquear", "Blokla"}, PED_JUMPING},
            Line{kNextWeapon, PED_CYCLE_WEAPON_RIGHT},
            Line{kPreviousWeapon, PED_CYCLE_WEAPON_LEFT},
        };
        constexpr std::array kMeleeBlocks{
            Block{Group::Movement, kMovementTitle, kMeleeMovement, 0},
            Block{Group::Combat, kCombatTitle, kMeleeCombat, 2},
        };

        constexpr std::array kDriveMovement{
            Line{{"Accelerate", "Accélérer", "Beschleunigen", "Accelera", "Acelerar", "Газ",
                  "Газ", "Acelerar", "Gaz"}, VEHICLE_ACCELERATE},
            Line{kBrake, VEHICLE_BRAKE},
            Line{kSteerLeft, VEHICLE_STEERLEFT},
            Line{kSteerRight, VEHICLE_STEERRIGHT},
            Line{{"Handbrake", "Frein à main", "Handbremse", "Freno a mano", "Freno de mano", "Ручне гальмо",
                  "Ручной тормоз", "Freio de mão", "El Freni"}, VEHICLE_HANDBRAKE},
            Line{kLeanForward, VEHICLE_STEERUP},
            Line{kLeanBack, VEHICLE_STEERDOWN},
            Line{{"Horn / Siren", "Klaxon / Sirène", "Hupe / Sirene", "Clacson / Sirena", "Claxon / Sirena",
                  "Сигнал / Сирена", "Сигнал / Сирена", "Buzina / Sirene", "Korna / Siren"},
                 VEHICLE_HORN},
        };
        constexpr std::array kDriveActions{
            Line{{"Get Out", "Descendre", "Aussteigen", "Scendi", "Bajar", "Вийти", "Выйти",
                  "Sair", "Araçtan İn"}, VEHICLE_ENTER_EXIT},
            Line{{"Side Mission", "Mission annexe", "Nebenmission", "Missione extra", "Misión secundaria",
                  "Побічна місія", "Побочная миссия", "Missão paralela", "Yan Görev"},
                 TOGGLE_SUBMISSIONS},
            Line{{"Skip Trip", "Passer le trajet", "Fahrt überspringen", "Salta viaggio", "Omitir viaje",
                  "Пропустити поїздку", "Пропустить поездку", "Pular viagem", "Yolculuğu Geç"},
                 CONVERSATION_YES},
            Line{kLookLeft, VEHICLE_LOOKLEFT},
            Line{kLookRight, VEHICLE_LOOKRIGHT},
            Line{kLookBehind, VEHICLE_LOOKBEHIND},
            Line{kMouseLook, VEHICLE_MOUSELOOK},
            Line{kCamera, CAMERA_CHANGE_VIEW_ALL_SITUATIONS},
        };
        constexpr std::array kDriveCombat{
            Line{{"Fire", "Tirer", "Schießen", "Spara", "Disparar", "Стріляти", "Стрелять",
                  "Atirar", "Ateş Et"}, VEHICLE_FIREWEAPON},
            Line{{"Second Fire / Nitro", "Tir 2 / Nitro", "Zweitfeuer / Nitro", "Fuoco 2 / Nitro", "Disparo 2 / Nitro",
                  "Друга зброя / Нітро", "Второе оружие / Нитро", "Segundo tiro / Nitro", "İkincil Ateş / Nitro"},
                 kSecondFire},
        };
        constexpr std::array kDriveRadio{
            Line{{"Next Station", "Station suivante", "Nächster Sender", "Stazione succ.", "Emisora siguiente",
                  "Наступна станція", "Следующая станция", "Próxima estação", "Sonraki İstasyon"},
                 VEHICLE_RADIO_STATION_UP},
            Line{{"Previous Station", "Station précédente", "Voriger Sender", "Stazione prec.", "Emisora anterior",
                  "Попередня станція", "Предыдущая станция", "Estação anterior", "Önceki İstasyon"},
                 VEHICLE_RADIO_STATION_DOWN},
            Line{{"Skip User Track", "Piste perso suivante", "Eigenen Titel weiter", "Salta brano", "Saltar pista propia",
                  "Наступна своя пісня", "Следующая своя песня", "Pular música própria", "Sonraki Parça"},
                 kTrackSkip},
        };
        constexpr std::array kDriveBlocks{
            Block{Group::Movement, {"DRIVING", "CONDUITE", "FAHREN", "GUIDA", "CONDUCCIÓN", "ВОДІННЯ",
                                    "ВОЖДЕНИЕ", "DIREÇÃO", "SÜRÜŞ"}, kDriveMovement, 0},
            Block{Group::Actions, kActionsTitle, kDriveActions, 1},
            Block{Group::Combat, kCombatTitle, kDriveCombat, 2},
            Block{Group::Radio, Same("RADIO", "РАДІО", "РАДИО", "RÁDIO", "RADYO"), kDriveRadio, 2},
        };

        // The stock game calls these "special controls": the arrow part of the number pad by default. Up on the
        // number pad is the action named DOWN, because the game counts a stick pushed forward as negative.
        constexpr std::array kMachineMovement{
            Line{{"Raise Front / Up", "Lever l'avant / Haut", "Vorn heben / Hoch", "Alza davanti / Su",
                  "Subir delante / Arriba", "Перед / Угору", "Перед / Вверх", "Erguer frente / Cima",
                  "Önü Kaldır / Yukarı"},
                 VEHICLE_TURRETDOWN},
            Line{{"Raise Back / Down", "Lever l'arrière / Bas", "Hinten heben / Runter", "Alza dietro / Giù",
                  "Subir detrás / Abajo", "Зад / Униз", "Зад / Вниз", "Erguer traseira / Baixo",
                  "Arkayı Kaldır / Aşağı"},
                 VEHICLE_TURRETUP},
            Line{{"Raise Left / Left", "Lever la gauche / Gauche", "Links heben / Links", "Alza sinistra / Sinistra",
                  "Subir izquierda / Izq.", "Лівий бік / Ліворуч", "Левый бок / Влево", "Erguer esquerda / Esq.",
                  "Solu Kaldır / Sol"},
                 VEHICLE_TURRETLEFT},
            Line{{"Raise Right / Right", "Lever la droite / Droite", "Rechts heben / Rechts", "Alza destra / Destra",
                  "Subir derecha / Der.", "Правий бік / Праворуч", "Правый бок / Вправо", "Erguer direita / Dir.",
                  "Sağı Kaldır / Sağ"},
                 VEHICLE_TURRETRIGHT},
        };
        constexpr std::array kMachineActions{
            Line{{"Hydraulics On / Off", "Hydraulique oui / non", "Hydraulik an / aus", "Idraulica sì / no",
                  "Hidráulica sí / no", "Гідравліка увімк. / вимк.", "Гидравлика вкл. / выкл.", "Hidráulica sim / não",
                  "Hidrolik Aç / Kapat"},
                 VEHICLE_HORN},
            Line{{"Hop", "Bond", "Hüpfen", "Salto", "Salto", "Підстрибнути", "Подпрыгнуть",
                  "Pulo", "Zıplat"}, TOGGLE_SUBMISSIONS},
        };
        constexpr std::array kMachineBlocks{
            Block{Group::Movement, {"HYDRAULICS, TURRETS, ARMS", "HYDRAULIQUE, TOURELLES", "HYDRAULIK, TÜRME, ARME",
                                    "IDRAULICA, TORRETTE", "HIDRÁULICA, TORRETAS", "ГІДРАВЛІКА, ВЕЖІ, СТРІЛИ",
                                    "ГИДРАВЛИКА, БАШНИ, СТРЕЛЫ", "HIDRÁULICA, TORRES, BRAÇOS",
                                    "HİDROLİK, TARETLER, KOLLAR"},
                  kMachineMovement, 0},
            Block{Group::Actions, {"LOWRIDERS", "LOWRIDERS", "LOWRIDER", "LOWRIDER", "LOWRIDERS", "ЛОУРАЙДЕРИ",
                                   "ЛОУРАЙДЕРЫ", "LOWRIDERS", "LOWRIDER'LAR"}, kMachineActions, 1},
        };

        constexpr std::array kFlyMovement{
            Line{{"Throttle / Climb", "Gaz / Monter", "Gas / Steigen", "Potenza / Sali", "Gas / Subir",
                  "Газ / Угору", "Газ / Вверх", "Acelerar / Subir", "Gaz / Yüksel"},
                 VEHICLE_ACCELERATE},
            Line{{"Slow Down / Descend", "Ralentir / Descendre", "Bremsen / Sinken", "Rallenta / Scendi",
                  "Frenar / Bajar", "Повільніше / Униз", "Медленнее / Вниз", "Reduzir / Descer", "Yavaşla / Alçal"},
                 VEHICLE_BRAKE},
            Line{{"Nose Down", "Piquer", "Nase runter", "Muso giù", "Bajar el morro", "Ніс униз",
                  "Нос вниз", "Nariz para baixo", "Burnu Aşağı"}, VEHICLE_STEERUP},
            Line{{"Nose Up", "Cabrer", "Nase hoch", "Muso su", "Subir el morro", "Ніс угору",
                  "Нос вверх", "Nariz para cima", "Burnu Yukarı"}, VEHICLE_STEERDOWN},
            Line{{"Roll Left", "Roulis à gauche", "Nach links rollen", "Rollio a sinistra", "Alabeo a la izquierda",
                  "Крен ліворуч", "Крен влево", "Girar para a esquerda", "Sola Yatır"},
                 VEHICLE_STEERLEFT},
            Line{{"Roll Right", "Roulis à droite", "Nach rechts rollen", "Rollio a destra", "Alabeo a la derecha",
                  "Крен праворуч", "Крен вправо", "Girar para a direita", "Sağa Yatır"},
                 VEHICLE_STEERRIGHT},
            Line{{"Turn Left", "Lacet à gauche", "Nach links gieren", "Imbardata a sinistra", "Guiñada a la izquierda",
                  "Поворот ліворуч", "Поворот влево", "Virar à esquerda", "Sola Dön"},
                 VEHICLE_LOOKLEFT},
            Line{{"Turn Right", "Lacet à droite", "Nach rechts gieren", "Imbardata a destra", "Guiñada a la derecha",
                  "Поворот праворуч", "Поворот вправо", "Virar à direita", "Sağa Dön"},
                 VEHICLE_LOOKRIGHT},
        };
        constexpr std::array kFlyActions{
            Line{{"Get Out", "Sortir", "Aussteigen", "Esci", "Salir", "Вийти", "Выйти", "Sair",
                  "Araçtan İn"}, VEHICLE_ENTER_EXIT},
            Line{{"Landing Gear", "Train d'atterrissage", "Fahrwerk", "Carrello", "Tren de aterrizaje", "Шасі",
                  "Шасси", "Trem de pouso", "İniş Takımı"},
                 TOGGLE_SUBMISSIONS},
            Line{{"Hydra: Fly", "Hydra : voler", "Hydra: fliegen", "Hydra: vola", "Hydra: volar", "Hydra: політ",
                  "Hydra: полёт", "Hydra: voar", "Hydra: Uçuş"}, VEHICLE_TURRETDOWN},
            Line{{"Hydra: Hover", "Hydra : planer", "Hydra: schweben", "Hydra: libra", "Hydra: flotar",
                  "Hydra: зависання", "Hydra: зависание", "Hydra: pairar", "Hydra: Havada Asılı"},
                 VEHICLE_TURRETUP},
            Line{kLookBehind, VEHICLE_LOOKBEHIND},
            Line{kMouseLook, VEHICLE_MOUSELOOK},
            Line{kCamera, CAMERA_CHANGE_VIEW_ALL_SITUATIONS},
        };
        constexpr std::array kFlyCombat{
            Line{{"Rockets / Flares", "Roquettes / Leurres", "Raketen / Täuschkörper", "Razzi / Diversivi",
                  "Cohetes / Bengalas", "Ракети / Пастки", "Ракеты / Ловушки", "Foguetes / Sinalizadores",
                  "Roketler / İşaret Fişeği"},
                 VEHICLE_FIREWEAPON},
            Line{{"Guns / Hydra Missiles", "Canons / Missiles", "Kanonen / Hydra-Raketen", "Cannoni / Missili",
                  "Cañones / Misiles", "Кулемети / Ракети Hydra", "Пулемёты / Ракеты Hydra", "Metralhadoras / Mísseis",
                  "Silahlar / Hydra Füzeleri"},
                 kSecondFire},
        };
        constexpr std::array kFlyBlocks{
            Block{Group::Movement, {"FLYING", "PILOTAGE", "FLIEGEN", "VOLO", "VUELO", "ПОЛІТ",
                                    "ПОЛЁТ", "VOO", "UÇUŞ"}, kFlyMovement, 0},
            Block{Group::Actions, kActionsTitle, kFlyActions, 1},
            Block{Group::Combat, kCombatTitle, kFlyCombat, 2},
        };

        constexpr std::array kBikeMovement{
            Line{{"Pedal", "Pédaler", "Treten", "Pedala", "Pedalear", "Крутити педалі",
                  "Крутить педали", "Pedalar", "Pedal Çevir"}, VEHICLE_ACCELERATE},
            Line{{"Brake", "Freiner", "Bremsen", "Frena", "Frenar", "Гальма", "Тормоз", "Frear",
                  "Fren"}, VEHICLE_BRAKE},
            Line{kSteerLeft, VEHICLE_STEERLEFT},
            Line{kSteerRight, VEHICLE_STEERRIGHT},
            Line{kLeanForward, VEHICLE_STEERUP},
            Line{kLeanBack, VEHICLE_STEERDOWN},
            Line{{"Bunny Hop", "Bunny hop", "Bunny Hop", "Bunny hop", "Bunny hop", "Стрибок", "Прыжок",
                  "Bunny hop", "Zıpla"}, kSecondFire},
        };
        constexpr std::array kBikeActions{
            Line{{"Get Off", "Descendre", "Absteigen", "Scendi", "Bajar", "Злізти", "Слезть",
                  "Descer", "İn"}, VEHICLE_ENTER_EXIT},
            Line{kLookLeft, VEHICLE_LOOKLEFT},
            Line{kLookRight, VEHICLE_LOOKRIGHT},
            Line{kLookBehind, VEHICLE_LOOKBEHIND},
            Line{kMouseLook, VEHICLE_MOUSELOOK},
            Line{kCamera, CAMERA_CHANGE_VIEW_ALL_SITUATIONS},
        };
        constexpr std::array kBikeCombat{
            Line{{"Fire", "Tirer", "Schießen", "Spara", "Disparar", "Стріляти", "Стрелять",
                  "Atirar", "Ateş Et"}, VEHICLE_FIREWEAPON},
        };
        constexpr std::array kBikeBlocks{
            Block{Group::Movement, {"RIDING", "CONDUITE", "FAHREN", "GUIDA", "CONDUCCIÓN", "ЇЗДА",
                                    "ЕЗДА", "PEDALAR", "BİSİKLET"}, kBikeMovement, 0},
            Block{Group::Actions, kActionsTitle, kBikeActions, 1},
            Block{Group::Combat, kCombatTitle, kBikeCombat, 2},
        };

        constexpr std::array kSwimMovement{
            Line{kForward, GO_FORWARD},
            Line{kBack, GO_BACK},
            Line{kLeft, GO_LEFT},
            Line{kRight, GO_RIGHT},
            Line{{"Swim Faster", "Nager plus vite", "Schneller schwimmen", "Nuota più veloce", "Nadar más rápido",
                  "Пливти швидше", "Плыть быстрее", "Nadar mais rápido", "Hızlı Yüz"},
                 PED_SPRINT},
            Line{{"Dive", "Plonger", "Tauchen", "Immergiti", "Bucear", "Пірнути", "Нырнуть",
                  "Mergulhar", "Dal"}, PED_FIREWEAPON},
            Line{{"Surface / Climb Out", "Remonter / Sortir", "Auftauchen / Rausklettern", "Riemergi / Esci",
                  "Emerger / Salir", "Випливти / Вилізти", "Всплыть / Вылезти", "Emergir / Sair da água",
                  "Yüzeye Çık / Sudan Çık"},
                 PED_JUMPING},
        };
        constexpr std::array kSwimActions{
            Line{{"Board a Boat", "Monter en bateau", "Boot besteigen", "Sali in barca", "Subir a un barco",
                  "Сісти в човен", "Сесть в лодку", "Subir em um barco", "Tekneye Bin"},
                 VEHICLE_ENTER_EXIT},
            Line{kLookBehind, PED_LOOKBEHIND},
            Line{kCamera, CAMERA_CHANGE_VIEW_ALL_SITUATIONS},
        };
        constexpr std::array kSwimBlocks{
            Block{Group::Movement, {"SWIMMING", "NAGE", "SCHWIMMEN", "NUOTO", "NATACIÓN", "ПЛАВАННЯ",
                                    "ПЛАВАНИЕ", "NATAÇÃO", "YÜZME"}, kSwimMovement, 0},
            Block{Group::Actions, kActionsTitle, kSwimActions, 1},
        };

        constexpr std::array kParachuteMovement{
            Line{{"Dive / Speed Up", "Piquer / Accélérer", "Sturzflug / Schneller", "Picchiata / Accelera",
                  "Picado / Acelerar", "Униз / Швидше", "Вниз / Быстрее", "Mergulho / Mais rápido", "Dal / Hızlan"},
                 GO_FORWARD},
            Line{{"Slow Down", "Ralentir", "Bremsen", "Rallenta", "Frenar", "Повільніше", "Медленнее",
                  "Mais devagar", "Yavaşla"}, GO_BACK},
            Line{kLeft, GO_LEFT},
            Line{kRight, GO_RIGHT},
        };
        constexpr std::array kParachuteActions{
            Line{{"Open Parachute", "Ouvrir le parachute", "Fallschirm öffnen", "Apri il paracadute",
                  "Abrir el paracaídas", "Розкрити парашут", "Раскрыть парашют", "Abrir o paraquedas", "Paraşütü Aç"},
                 PED_FIREWEAPON},
            Line{{"Release Parachute", "Larguer le parachute", "Fallschirm abwerfen", "Sgancia il paracadute",
                  "Soltar el paracaídas", "Відчепити парашут", "Отцепить парашют", "Soltar o paraquedas",
                  "Paraşütü Bırak"},
                 VEHICLE_ENTER_EXIT},
            Line{kCamera, CAMERA_CHANGE_VIEW_ALL_SITUATIONS},
        };
        constexpr std::array kParachuteBlocks{
            Block{Group::Movement, kMovementTitle, kParachuteMovement, 0},
            Block{Group::Actions, kActionsTitle, kParachuteActions, 1},
        };

        constexpr std::array kSituations{
            Situation{{"On Foot", "À pied", "Zu Fuß", "A piedi", "A pie", "Пішки", "Пешком", "A pé",
                       "Yaya"}, kFootBlocks},
            Situation{{"Aiming", "Visée", "Zielen", "Mira", "Apuntar", "Прицілювання", "Прицеливание",
                       "Mirando", "Nişan Alma"}, kAimBlocks},
            Situation{{"Melee", "Corps à corps", "Nahkampf", "Corpo a corpo", "Cuerpo a cuerpo", "Ближній бій",
                       "Ближний бой", "Corpo a corpo", "Yakın Dövüş"}, kMeleeBlocks},
            Situation{{"Land / Water Vehicles", "Véhicules / Bateaux", "Land- / Wasserfahrzeuge", "Veicoli / Barche",
                       "Vehículos / Barcos", "Машини й човни", "Машины и лодки", "Veículos / Barcos",
                       "Kara / Deniz Araçları"},
                      kDriveBlocks},
            Situation{{"Special Vehicles", "Véhicules spéciaux", "Spezialfahrzeuge", "Veicoli speciali",
                       "Vehículos especiales", "Спецтранспорт", "Спецтранспорт", "Veículos especiais", "Özel Araçlar"},
                      kMachineBlocks},
            Situation{{"Aircraft", "Aéronefs", "Luftfahrzeuge", "Velivoli", "Aeronaves", "Літаки й вертольоти",
                       "Самолёты и вертолёты", "Aeronaves", "Hava Araçları"}, kFlyBlocks},
            Situation{{"Bicycle", "Vélo", "Fahrrad", "Bicicletta", "Bicicleta", "Велосипед",
                       "Велосипед", "Bicicleta", "Bisiklet"}, kBikeBlocks},
            Situation{{"Swimming", "Nage", "Schwimmen", "Nuoto", "Natación", "Плавання", "Плавание",
                       "Natação", "Yüzme"}, kSwimBlocks},
            Situation{{"Parachute", "Parachute", "Fallschirm", "Paracadute", "Paracaídas", "Парашут",
                       "Парашют", "Paraquedas", "Paraşüt"}, kParachuteBlocks},
        };

        // --- What is active at the same time ----------------------------------------------------------

        // The game looks at a different set of actions on foot, through a scope and in a vehicle
        // (AffectControllerStateOn_ButtonDown). Two actions get in each other's way only if some set has both.
        constexpr unsigned kOnFoot = 1;
        constexpr unsigned kThroughScope = 2;
        constexpr unsigned kDriving = 4;

        unsigned SetsOf(int action)
        {
            switch (action)
            {
            case PED_FIREWEAPON:
            case PED_FIREWEAPON_ALT:
            case PED_LOCK_TARGET:
            case GO_FORWARD:
            case GO_BACK:
            case GO_LEFT:
            case GO_RIGHT:
            case SNEAK_ABOUT:
            case PED_DUCK:
            case GROUP_CONTROL_FWD:
            case GROUP_CONTROL_BWD:
            case PED_1RST_PERSON_LOOK_LEFT:
            case PED_1RST_PERSON_LOOK_RIGHT:
                return kOnFoot | kThroughScope;
            case PED_LOOKBEHIND:
            case PED_JUMPING:
            case PED_ANSWER_PHONE:
            case PED_CYCLE_WEAPON_LEFT:
            case PED_CYCLE_WEAPON_RIGHT:
            case PED_SPRINT:
                return kOnFoot;
            case PED_SNIPER_ZOOM_IN:
            case PED_SNIPER_ZOOM_OUT:
                return kThroughScope;
            case VEHICLE_ENTER_EXIT:
                return kOnFoot | kDriving;
            case CAMERA_CHANGE_VIEW_ALL_SITUATIONS:
            case CONVERSATION_YES:
            case CONVERSATION_NO:
            case NETWORK_TALK:
                return kOnFoot | kThroughScope | kDriving;
            case VEHICLE_FIREWEAPON:
            case VEHICLE_FIREWEAPON_ALT:
            case VEHICLE_STEERLEFT:
            case VEHICLE_STEERRIGHT:
            case VEHICLE_STEERUP:
            case VEHICLE_STEERDOWN:
            case VEHICLE_ACCELERATE:
            case VEHICLE_BRAKE:
            case VEHICLE_RADIO_STATION_UP:
            case VEHICLE_RADIO_STATION_DOWN:
            case kTrackSkip:
            case VEHICLE_HORN:
            case TOGGLE_SUBMISSIONS:
            case VEHICLE_HANDBRAKE:
            case VEHICLE_LOOKLEFT:
            case VEHICLE_LOOKRIGHT:
            case VEHICLE_LOOKBEHIND:
            case VEHICLE_MOUSELOOK:
            case VEHICLE_TURRETLEFT:
            case VEHICLE_TURRETRIGHT:
            case VEHICLE_TURRETUP:
            case VEHICLE_TURRETDOWN:
                return kDriving;
            default:
                return 0; // for a gamepad, for multiplayer, or unused
            }
        }

        // --- The table ----------------------------------------------------------------------------------

        // The keys of one action; 0 where there is none.
        struct Keys
        {
            int first = 0;
            int second = 0;
            int mouse = 0;

            // The order of the two keys makes no difference to the game.
            bool operator==(const Keys& other) const
            {
                return mouse == other.mouse && ((first == other.first && second == other.second) ||
                                                (first == other.second && second == other.first));
            }
        };

        using Table = std::array<Keys, kActionCount>;

        Keys Read(int action)
        {
            const CControllerAction& entry = ControlsManager.m_actions[action];
            const auto key = [](unsigned int code) { return code == rsNULL ? 0 : static_cast<int>(code); };
            return {key(entry.keys[CONTROLLER_KEYBOARD1].keyCode), key(entry.keys[CONTROLLER_KEYBOARD2].keyCode),
                    static_cast<int>(entry.keys[CONTROLLER_MOUSE].keyCode)};
        }

        void Write(int action, Keys keys)
        {
            if (keys.first == 0)
            {
                std::swap(keys.first, keys.second);
            }
            CControllerAction& entry = ControlsManager.m_actions[action];
            entry.keys[CONTROLLER_KEYBOARD1].keyCode = keys.first ? keys.first : rsNULL;
            entry.keys[CONTROLLER_KEYBOARD2].keyCode = keys.second ? keys.second : rsNULL;
            entry.keys[CONTROLLER_MOUSE].keyCode = keys.mouse;

            // The game also numbers an action's inputs in the order they were set, and shows them in that order.
            unsigned int order = 0;
            const auto number = [&](int place, bool used) { entry.keys[place].priority = used ? ++order : 0; };
            number(CONTROLLER_KEYBOARD1, keys.first != 0);
            number(CONTROLLER_KEYBOARD2, keys.second != 0);
            number(CONTROLLER_MOUSE, keys.mouse != 0);
            number(CONTROLLER_PAD, entry.keys[CONTROLLER_PAD].keyCode != 0);
        }

        Table ReadAll()
        {
            Table table;
            for (int action = 0; action < kActionCount; ++action)
            {
                table[action] = Read(action);
            }
            return table;
        }

        void WriteAll(const Table& table)
        {
            for (int action = 0; action < kActionCount; ++action)
            {
                Write(action, table[action]);
            }
        }

        // Compares only what the mod shows. The rest is for gamepads or unused.
        bool SameKeys(const Table& a, const Table& b)
        {
            for (const Situation& situation : kSituations)
            {
                for (const Block& block : situation.blocks)
                {
                    for (const Line& line : block.lines)
                    {
                        if (!(a[line.action] == b[line.action]))
                        {
                            return false;
                        }
                    }
                }
            }
            return true;
        }

        // --- Schemes ------------------------------------------------------------------------------------

        // The game's own keys (InitDefaultControlConfiguration and InitDefaultControlConfigMouse). They follow
        // the language, for keyboards with another order of letters.
        Table DefaultKeys()
        {
            const localization::Language language = localization::OfGame();
            const bool french = language == localization::Language::French;
            const bool german = language == localization::Language::German;

            Table t;
            t[GO_FORWARD] = {rsUP, french ? 'Z' : 'W'};
            t[GO_BACK] = {rsDOWN, 'S'};
            t[GO_LEFT] = {rsLEFT, french ? 'Q' : 'A'};
            t[GO_RIGHT] = {rsRIGHT, 'D'};
            t[PED_SPRINT] = {rsSPACE};
            t[SNEAK_ABOUT] = {rsLALT};
            t[PED_JUMPING] = {rsLSHIFT, rsRCTRL};
            t[PED_DUCK] = {'C'};
            t[VEHICLE_ENTER_EXIT] = {rsENTER, 'F'};
            t[PED_ANSWER_PHONE] = {rsTAB};
            t[CONVERSATION_YES] = {german ? 'Z' : 'Y'};
            t[CONVERSATION_NO] = {'N'};
            t[GROUP_CONTROL_FWD] = {'G'};
            t[GROUP_CONTROL_BWD] = {'H'};
            t[PED_LOOKBEHIND] = {rsPADEND, 0, rsMOUSEMIDDLEBUTTON};
            t[CAMERA_CHANGE_VIEW_ALL_SITUATIONS] = {'V', rsHOME};
            t[PED_FIREWEAPON] = {rsPADINS, rsLCTRL, rsMOUSELEFTBUTTON};
            t[PED_FIREWEAPON_ALT] = {'\\'};
            t[PED_LOCK_TARGET] = {rsDEL, rsCAPSLK, rsMOUSERIGHTBUTTON};
            t[PED_CYCLE_WEAPON_RIGHT] = {'E', rsPADENTER, rsMOUSEWHEELDOWNBUTTON};
            t[PED_CYCLE_WEAPON_LEFT] = {french ? 'A' : 'Q', rsPADDEL, rsMOUSEWHEELUPBUTTON};
            t[PED_SNIPER_ZOOM_IN] = {rsPGUP, german ? 'Y' : 'X', rsMOUSEWHEELUPBUTTON};
            t[PED_SNIPER_ZOOM_OUT] = {rsPGDN, french ? 'W' : 'Z', rsMOUSEWHEELDOWNBUTTON};
            t[PED_1RST_PERSON_LOOK_LEFT] = {rsPADLEFT};
            t[PED_1RST_PERSON_LOOK_RIGHT] = {rsPADRIGHT};
            t[PED_1RST_PERSON_LOOK_UP] = {rsPADDOWN};
            t[PED_1RST_PERSON_LOOK_DOWN] = {rsPADUP};
            t[PED_CENTER_CAMERA_BEHIND_PLAYER] = {'#'};
            t[PED_CYCLE_TARGET_LEFT] = {'['};
            t[PED_CYCLE_TARGET_RIGHT] = {']'};

            t[VEHICLE_ACCELERATE] = {french ? 'Z' : 'W'};
            t[VEHICLE_BRAKE] = {'S'};
            t[VEHICLE_STEERLEFT] = {french ? 'Q' : 'A', rsLEFT};
            t[VEHICLE_STEERRIGHT] = {'D', rsRIGHT};
            t[VEHICLE_STEERUP] = {rsUP};
            t[VEHICLE_STEERDOWN] = {rsDOWN};
            t[VEHICLE_HANDBRAKE] = {rsSPACE, rsRCTRL};
            t[VEHICLE_HORN] = {rsCAPSLK, 'H'};
            t[TOGGLE_SUBMISSIONS] = {french ? 233 : '2', rsPLUS};
            t[VEHICLE_FIREWEAPON] = {rsRCTRL, rsLALT, rsMOUSELEFTBUTTON};
            t[VEHICLE_FIREWEAPON_ALT] = {rsLCTRL, rsPADINS};
            t[VEHICLE_LOOKLEFT] = {french ? 'A' : 'Q'};
            t[VEHICLE_LOOKRIGHT] = {'E'};
            t[VEHICLE_LOOKBEHIND] = {0, 0, rsMOUSEMIDDLEBUTTON};
            t[VEHICLE_MOUSELOOK] = {0, 0, rsMOUSERIGHTBUTTON};
            t[VEHICLE_RADIO_STATION_UP] = {rsINS, french ? '`' : '4', rsMOUSEWHEELUPBUTTON};
            t[VEHICLE_RADIO_STATION_DOWN] = {rsDEL, 'R', rsMOUSEWHEELDOWNBUTTON};
            t[kTrackSkip] = {rsF5};
            t[VEHICLE_TURRETLEFT] = {rsPADLEFT};
            t[VEHICLE_TURRETRIGHT] = {rsPADRIGHT};
            t[VEHICLE_TURRETUP] = {rsPADDOWN, rsEND};
            t[VEHICLE_TURRETDOWN] = {rsPADUP, rsDEL};
            return t;
        }

        // The keys most newer games use: sprint on Shift, jump on Space, crouch on Ctrl, action on E.
        Table ModernKeys()
        {
            Table t = DefaultKeys();
            t[PED_SPRINT] = {rsLSHIFT};
            t[PED_JUMPING] = {rsSPACE};
            t[PED_DUCK] = {rsLCTRL};
            t[PED_FIREWEAPON] = {rsPADINS, 0, rsMOUSELEFTBUTTON};
            t[PED_ANSWER_PHONE] = {'E', rsTAB};
            t[PED_CYCLE_WEAPON_RIGHT] = {'R', rsPADENTER, rsMOUSEWHEELDOWNBUTTON};
            t[PED_LOOKBEHIND] = {'C', rsPADEND, rsMOUSEMIDDLEBUTTON};
            t[VEHICLE_LOOKBEHIND] = {'C', 0, rsMOUSEMIDDLEBUTTON};
            t[VEHICLE_HANDBRAKE] = {rsSPACE};
            t[VEHICLE_FIREWEAPON] = {rsRCTRL, 0, rsMOUSELEFTBUTTON};
            t[VEHICLE_FIREWEAPON_ALT] = {rsLSHIFT, rsLCTRL};
            t[VEHICLE_TURRETDOWN] = {rsPADUP};
            return t;
        }

        // For the mouse in the left hand: the right hand rests on the arrow keys, and the two main mouse buttons
        // change places.
        Table LeftHandedKeys()
        {
            Table t = DefaultKeys();
            t[GO_FORWARD] = {rsUP, 'I'};
            t[GO_BACK] = {rsDOWN, 'K'};
            t[GO_LEFT] = {rsLEFT, 'J'};
            t[GO_RIGHT] = {rsRIGHT, 'L'};
            t[PED_SPRINT] = {rsRSHIFT};
            t[SNEAK_ABOUT] = {rsRALT};
            t[PED_JUMPING] = {rsRCTRL};
            t[PED_DUCK] = {rsPADINS};
            t[VEHICLE_ENTER_EXIT] = {rsENTER};
            t[PED_ANSWER_PHONE] = {rsEND};
            t[CONVERSATION_YES] = {rsPLUS};
            t[CONVERSATION_NO] = {rsMINUS};
            t[GROUP_CONTROL_FWD] = {rsPADHOME};
            t[GROUP_CONTROL_BWD] = {rsPADPGUP};
            t[CAMERA_CHANGE_VIEW_ALL_SITUATIONS] = {rsHOME};
            t[PED_FIREWEAPON] = {0, 0, rsMOUSERIGHTBUTTON};
            t[PED_LOCK_TARGET] = {rsDEL, 0, rsMOUSELEFTBUTTON};
            t[PED_CYCLE_WEAPON_RIGHT] = {rsPGDN, 0, rsMOUSEWHEELDOWNBUTTON};
            t[PED_CYCLE_WEAPON_LEFT] = {rsPGUP, 0, rsMOUSEWHEELUPBUTTON};
            t[PED_SNIPER_ZOOM_IN] = {rsPGUP, 0, rsMOUSEWHEELUPBUTTON};
            t[PED_SNIPER_ZOOM_OUT] = {rsPGDN, 0, rsMOUSEWHEELDOWNBUTTON};

            t[VEHICLE_ACCELERATE] = {rsUP};
            t[VEHICLE_BRAKE] = {rsDOWN};
            t[VEHICLE_STEERLEFT] = {rsLEFT};
            t[VEHICLE_STEERRIGHT] = {rsRIGHT};
            t[VEHICLE_STEERUP] = {'I'};
            t[VEHICLE_STEERDOWN] = {'K'};
            t[VEHICLE_HANDBRAKE] = {rsRCTRL};
            t[VEHICLE_HORN] = {rsPADINS};
            t[TOGGLE_SUBMISSIONS] = {rsPAD5};
            t[VEHICLE_FIREWEAPON] = {0, 0, rsMOUSERIGHTBUTTON};
            t[VEHICLE_FIREWEAPON_ALT] = {rsRSHIFT};
            t[VEHICLE_LOOKLEFT] = {rsPADHOME};
            t[VEHICLE_LOOKRIGHT] = {rsPADPGUP};
            t[VEHICLE_LOOKBEHIND] = {rsPADEND, 0, rsMOUSEMIDDLEBUTTON};
            t[VEHICLE_MOUSELOOK] = {0, 0, rsMOUSELEFTBUTTON};
            t[VEHICLE_RADIO_STATION_UP] = {rsINS, 0, rsMOUSEWHEELUPBUTTON};
            t[VEHICLE_RADIO_STATION_DOWN] = {rsDEL, 0, rsMOUSEWHEELDOWNBUTTON};
            t[VEHICLE_TURRETUP] = {rsPADDOWN};
            t[VEHICLE_TURRETDOWN] = {rsPADUP};
            return t;
        }

        constexpr int kReadyMadeCount = 3;

        Table ReadyMade(int scheme)
        {
            switch (scheme)
            {
            case 1:
                return ModernKeys();
            case 2:
                return LeftHandedKeys();
            default:
                return DefaultKeys();
            }
        }

        // The player's own keys, kept while a ready-made scheme is in use. A function-local static,
        // constructed on first use (see Log.cpp for why).
        std::optional<Table>& OwnKeys()
        {
            static std::optional<Table> table;
            return table;
        }

        std::filesystem::path OwnKeysFile()
        {
            return AssetDirectory() / "own-keys.json";
        }

        void SaveOwnKeys(const Table& table)
        {
            json list = json::array();
            for (const Keys& keys : table)
            {
                list.push_back({keys.first, keys.second, keys.mouse});
            }
            if (!SaveFile(OwnKeysFile(), json{{"keys", list}}.dump() + '\n'))
            {
                log::Warning("Couldn't save the player's own keys to {}", log::ToUtf8(OwnKeysFile()));
            }
        }

        void LoadOwnKeys()
        {
            std::ifstream file(OwnKeysFile());
            if (!file)
            {
                return; // the player has never changed a key
            }
            const json root = json::parse(file, nullptr, false);
            if (!root.is_object() || !root.contains("keys") || !root["keys"].is_array() ||
                root["keys"].size() != kActionCount)
            {
                log::Warning("own-keys.json is damaged: ignored");
                return;
            }
            Table table;
            for (int action = 0; action < kActionCount; ++action)
            {
                const json& entry = root["keys"][action];
                if (!entry.is_array() || entry.size() != 3 ||
                    !std::ranges::all_of(entry, [](const json& code) { return code.is_number_integer(); }))
                {
                    log::Warning("own-keys.json is damaged: ignored");
                    return;
                }
                const auto code = [&](int place, int last)
                {
                    const int value = entry[place].get<int>();
                    return value > 0 && value <= last ? value : 0;
                };
                table[action] = {code(0, rsNULL - 1), code(1, rsNULL - 1), code(2, rsMOUSEX2BUTTON)};
            }
            OwnKeys() = table;
        }

        // The ready-made scheme in use, or nothing.
        std::optional<int> ReadyMadeInUse(const Table& table)
        {
            for (int scheme = 0; scheme < kReadyMadeCount; ++scheme)
            {
                if (SameKeys(table, ReadyMade(scheme)))
                {
                    return scheme;
                }
            }
            return std::nullopt;
        }

        // Keys that belong to no ready-made scheme are the player's own: remember them.
        void RememberOwnKeys()
        {
            const Table table = ReadAll();
            if (ReadyMadeInUse(table) || (OwnKeys() && SameKeys(*OwnKeys(), table)))
            {
                return;
            }
            OwnKeys() = table;
            SaveOwnKeys(table);
        }

        // --- Waiting for a key ----------------------------------------------------------------------------

        // Named keys and where the game keeps their state. The other keys are in standardKeys, by character.
        struct NamedKey
        {
            int code;
            short CKeyboardState::*state;
        };
        constexpr std::array kNamedKeys{
            NamedKey{rsESC, &CKeyboardState::esc},
            NamedKey{rsINS, &CKeyboardState::insert},
            NamedKey{rsDEL, &CKeyboardState::del},
            NamedKey{rsHOME, &CKeyboardState::home},
            NamedKey{rsEND, &CKeyboardState::end},
            NamedKey{rsPGUP, &CKeyboardState::pgup},
            NamedKey{rsPGDN, &CKeyboardState::pgdn},
            NamedKey{rsUP, &CKeyboardState::up},
            NamedKey{rsDOWN, &CKeyboardState::down},
            NamedKey{rsLEFT, &CKeyboardState::left},
            NamedKey{rsRIGHT, &CKeyboardState::right},
            NamedKey{rsSCROLL, &CKeyboardState::scroll},
            NamedKey{rsPAUSE, &CKeyboardState::pause},
            NamedKey{rsNUMLOCK, &CKeyboardState::numlock},
            NamedKey{rsDIVIDE, &CKeyboardState::div},
            NamedKey{rsTIMES, &CKeyboardState::mul},
            NamedKey{rsMINUS, &CKeyboardState::sub},
            NamedKey{rsPLUS, &CKeyboardState::add},
            NamedKey{rsPADENTER, &CKeyboardState::enter},
            NamedKey{rsPADDEL, &CKeyboardState::decimal},
            NamedKey{rsPADEND, &CKeyboardState::num1},
            NamedKey{rsPADDOWN, &CKeyboardState::num2},
            NamedKey{rsPADPGDN, &CKeyboardState::num3},
            NamedKey{rsPADLEFT, &CKeyboardState::num4},
            NamedKey{rsPAD5, &CKeyboardState::num5},
            NamedKey{rsPADRIGHT, &CKeyboardState::num6},
            NamedKey{rsPADHOME, &CKeyboardState::num7},
            NamedKey{rsPADUP, &CKeyboardState::num8},
            NamedKey{rsPADPGUP, &CKeyboardState::num9},
            NamedKey{rsPADINS, &CKeyboardState::num0},
            NamedKey{rsBACKSP, &CKeyboardState::back},
            NamedKey{rsTAB, &CKeyboardState::tab},
            NamedKey{rsCAPSLK, &CKeyboardState::capslock},
            NamedKey{rsENTER, &CKeyboardState::extenter},
            NamedKey{rsLSHIFT, &CKeyboardState::lshift},
            NamedKey{rsRSHIFT, &CKeyboardState::rshift},
            NamedKey{rsRALT, &CKeyboardState::rmenu}, // before Left Ctrl: AltGr presses both
            NamedKey{rsLCTRL, &CKeyboardState::lctrl},
            NamedKey{rsRCTRL, &CKeyboardState::rctrl},
            NamedKey{rsLALT, &CKeyboardState::lmenu},
            NamedKey{rsLWIN, &CKeyboardState::lwin},
            NamedKey{rsRWIN, &CKeyboardState::rwin},
            NamedKey{rsAPPS, &CKeyboardState::apps},
        };
        constexpr int kFunctionKeyCount = 12;
        constexpr int kCharacterCount = 256;

        // The key that is down now, by the game's number; 0 if there is none.
        int KeyDown()
        {
            const CKeyboardState& state = CPad::NewKeyState;
            for (const NamedKey& key : kNamedKeys)
            {
                if (state.*key.state != 0)
                {
                    return key.code;
                }
            }
            for (int i = 0; i < kFunctionKeyCount; ++i)
            {
                if (state.FKeys[i] != 0)
                {
                    return rsF1 + i;
                }
            }
            for (int character = 1; character < kCharacterCount; ++character)
            {
                if (state.standardKeys[character] != 0)
                {
                    return character;
                }
            }
            return 0;
        }

        int MouseButtonDown()
        {
            const CMouseControllerState& state = CPad::NewMouseControllerState;
            const std::array<std::pair<unsigned char, int>, 7> buttons{{
                {state.lmb, rsMOUSELEFTBUTTON},
                {state.rmb, rsMOUSERIGHTBUTTON},
                {state.mmb, rsMOUSEMIDDLEBUTTON},
                {state.wheelUp, rsMOUSEWHEELUPBUTTON},
                {state.wheelDown, rsMOUSEWHEELDOWNBUTTON},
                {state.bmx1, rsMOUSEX1BUTTON},
                {state.bmx2, rsMOUSEX2BUTTON},
            }};
            for (const auto& [down, code] : buttons)
            {
                if (down)
                {
                    return code;
                }
            }
            return 0;
        }

        // As on the stock page: F1 to F3 belong to the replays, and the Windows keys to Windows.
        bool IsReserved(int code)
        {
            return code == rsF1 || code == rsF2 || code == rsF3 || code == rsLWIN || code == rsRWIN;
        }

        bool gCaptureReady = false; // everything has been let go since the wait began

        std::string LabelOf(int action)
        {
            for (const Situation& situation : kSituations)
            {
                for (const Block& block : situation.blocks)
                {
                    for (const Line& line : block.lines)
                    {
                        if (line.action == action)
                        {
                            return std::string(Tr(line.label));
                        }
                    }
                }
            }
            return {};
        }

        bool Remove(Keys& keys, const Input& input)
        {
            bool removed = false;
            const auto take = [&](int& place)
            {
                if (place == input.code)
                {
                    place = 0;
                    removed = true;
                }
            };
            if (input.mouse)
            {
                take(keys.mouse);
            }
            else
            {
                take(keys.first);
                take(keys.second);
            }
            return removed;
        }
    }

    void Install()
    {
        LoadOwnKeys();
    }

    std::span<const Situation> Situations()
    {
        return kSituations;
    }

    Inputs InputsOf(int action)
    {
        const Keys keys = Read(action);
        Inputs inputs;
        for (const Input& input : {Input{false, keys.first}, Input{false, keys.second}, Input{true, keys.mouse}})
        {
            if (input.code != 0)
            {
                inputs.list[inputs.count++] = input;
            }
        }
        return inputs;
    }

    bool HasUnsetAction(const Situation& situation)
    {
        return std::ranges::any_of(situation.blocks, [](const Block& block) {
            return std::ranges::any_of(block.lines, [](const Line& line) { return InputsOf(line.action).count == 0; });
        });
    }

    std::string Assign(int action, const std::optional<Input>& replaced, const Input& input)
    {
        if (input.code == 0 || replaced == input)
        {
            return {};
        }

        std::string losers;
        for (int other = 0; other < kActionCount; ++other)
        {
            if (other == action || (SetsOf(other) & SetsOf(action)) == 0)
            {
                continue;
            }
            Keys keys = Read(other);
            if (!Remove(keys, input))
            {
                continue;
            }
            Write(other, keys);
            if (const std::string label = LabelOf(other); !label.empty())
            {
                losers += (losers.empty() ? "" : ", ") + label;
            }
        }

        Keys keys = Read(action);
        Remove(keys, input); // it may be in this action's other place
        if (input.mouse)
        {
            if (replaced)
            {
                Remove(keys, *replaced);
            }
            keys.mouse = input.code;
        }
        else
        {
            const bool intoFirst = replaced && !replaced->mouse && keys.first == replaced->code;
            if (replaced)
            {
                Remove(keys, *replaced);
            }
            (intoFirst || keys.first == 0 ? keys.first : keys.second) = input.code;
        }
        Write(action, keys);
        log::Info("Controls: {} gets {} {}{}", LabelOf(action), input.mouse ? "mouse button" : "key", input.code,
                  losers.empty() ? "" : ", taken from " + losers);
        RememberOwnKeys();
        return losers;
    }

    void Clear(int action, const Input& input)
    {
        Keys keys = Read(action);
        if (Remove(keys, input))
        {
            Write(action, keys);
            RememberOwnKeys();
        }
    }

    int SchemeCount()
    {
        return kReadyMadeCount + (OwnKeys() ? 1 : 0);
    }

    std::string SchemeName(int scheme)
    {
        static constexpr std::array<Text, kReadyMadeCount + 1> kNames{{
            {"Default", "Par défaut", "Standard", "Predefinito", "Predeterminado", "Стандартна", "Стандартная",
             "Padrão", "Varsayılan"},
            {"Modern", "Moderne", "Modern", "Moderno", "Moderno", "Сучасна", "Современная", "Moderno", "Modern"},
            {"Left-Handed", "Gaucher", "Linkshänder", "Mancino", "Zurdo", "Для шульги", "Для левши", "Canhoto",
             "Solak"},
            {"Custom", "Personnalisé", "Eigene", "Personalizzato", "Personalizado", "Власна", "Своя", "Personalizado",
             "Özel"},
        }};
        return std::string(Tr(kNames[std::clamp(scheme, 0, kReadyMadeCount)]));
    }

    int CurrentScheme()
    {
        const Table table = ReadAll();
        if (const std::optional<int> scheme = ReadyMadeInUse(table))
        {
            return *scheme;
        }
        // Keys changed outside the mod, on the stock page or by an older version, are the player's own too.
        RememberOwnKeys();
        return kReadyMadeCount;
    }

    void ApplyScheme(int scheme)
    {
        RememberOwnKeys();
        WriteAll(scheme >= kReadyMadeCount && OwnKeys() ? *OwnKeys() : ReadyMade(scheme));
    }

    void StartCapture()
    {
        gCaptureReady = false;
    }

    Capture UpdateCapture(Input& input)
    {
        const int key = KeyDown();
        const int button = MouseButtonDown();
        if (!gCaptureReady)
        {
            gCaptureReady = key == 0 && button == 0;
            return Capture::Waiting;
        }
        if (key == rsESC)
        {
            return Capture::Cancelled;
        }
        if (IsReserved(key))
        {
            return Capture::Refused;
        }
        if (key == 0 && button == 0)
        {
            return Capture::Waiting;
        }
        input = key != 0 ? Input{false, key} : Input{true, button};
        return Capture::Taken;
    }

    bool AnythingDown()
    {
        return KeyDown() != 0 || MouseButtonDown() != 0;
    }
}
