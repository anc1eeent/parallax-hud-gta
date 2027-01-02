#include "games/sa/GameSettings.h"

#include <plugin.h>
#include <CAudioEngine.h>
#include <CCamera.h>
#include <CMenuManager.h>
#include <CRenderer.h>
#include <CVehicle.h>
#include <Fx_c.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

#include "core/Log.h"
#include "games/sa/Brightness.h"
#include "games/sa/KeyBindings.h"
#include "games/sa/ModSettings.h"
#include "games/sa/ModsTab.h"
#include "games/sa/VideoSettings.h"

namespace parallax::sa::game_settings
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // Changes are saved once no new change has come for this long.
        constexpr auto kSaveDelay = std::chrono::seconds(1);

        // --- Sliders ----------------------------------------------------------------------------
        // The game stores the value itself, not a slider position, so any number of steps works.

        int ToStep(float value, float min, float max)
        {
            return std::clamp(static_cast<int>(std::lround((value - min) / (max - min) * kSliderSteps)), 0,
                              kSliderSteps);
        }

        float FromStep(int step, float min, float max)
        {
            return min + (max - min) * static_cast<float>(step) / kSliderSteps;
        }

        // Ranges of the stock sliders (CMenuManager::CheckSliderMovement, 0x573440).
        constexpr float kDrawDistanceMin = 0.925f;
        constexpr float kDrawDistanceMax = 1.8f;
        constexpr float kVolumeMax = 64.0f;
        constexpr float kMouseSensitivityMin = 1.0f / 3200.0f;
        constexpr float kMouseSensitivityMax = 1.0f / 200.0f;

        // The game's defaults (CMenuManager::SetDefaultPreferences, 0x573AE0).
        constexpr float kDefaultDrawDistance = 1.2f;
        constexpr char kDefaultVolume = 64;
        constexpr float kDefaultMouseSensitivity = 0.0025f;

        // The middle of the brightness slider is the normal picture. In the game's own values the normal
        // one is not in the middle, so the two halves of the slider have different step sizes.
        constexpr int kMiddleStep = kSliderSteps / 2;

        int BrightnessStep()
        {
            const int value = FrontEndMenuManager.m_nPrefsBrightness;
            const bool dark = value <= brightness::kNormal;
            const auto from = static_cast<float>(dark ? brightness::kMin : brightness::kNormal);
            const auto to = static_cast<float>(dark ? brightness::kNormal : brightness::kMax);
            const long step = std::lround((static_cast<float>(value) - from) / (to - from) * kMiddleStep);
            return std::clamp(static_cast<int>(step) + (dark ? 0 : kMiddleStep), 0, kSliderSteps);
        }

        // Only the value: games/sa/Brightness applies it to every frame.
        void SetBrightnessStep(int step)
        {
            const bool dark = step <= kMiddleStep;
            const int from = dark ? brightness::kMin : brightness::kNormal;
            const int to = dark ? brightness::kNormal : brightness::kMax;
            const auto part = static_cast<float>(dark ? step : step - kMiddleStep) / kMiddleStep;
            FrontEndMenuManager.m_nPrefsBrightness = from + static_cast<int>(std::lround((to - from) * part));
        }

        void SetDrawDistance(float value)
        {
            FrontEndMenuManager.m_fPrefsLOD = value;
            CRenderer::ms_lodDistScale = value;
        }

        void SetRadioVolume(char value)
        {
            FrontEndMenuManager.m_nPrefsMusicVolume = value;
            AudioEngine.SetMusicMasterVolume(value);
        }

        void SetEffectsVolume(char value)
        {
            FrontEndMenuManager.m_nPrefsSfxVolume = value;
            AudioEngine.SetEffectsMasterVolume(value);
        }

        bool MouseAndKeyboard()
        {
            return FrontEndMenuManager.m_nController == 0;
        }

        void SetGamepad(bool on)
        {
            FrontEndMenuManager.m_nController = on ? 1 : 0;
            // The camera follows the mouse only with mouse and keyboard.
            CCamera::m_bUseMouse3rdPerson = !on;
        }

        // --- Choices ----------------------------------------------------------------------------

        constexpr Text kOff{"Off", "Désactivé", "Aus", "Disattivo", "Desactivado", "Вимк.", "Выкл.", "Desativado",
                            "Kapalı"};
        constexpr std::array<Text, 3> kRadarModes{{
            {"Map & Blips", "Carte et icônes", "Karte und Symbole", "Mappa e icone", "Mapa e iconos",
             "Карта й позначки", "Карта и метки", "Mapa e ícones", "Harita ve Simgeler"},
            {"Blips Only", "Icônes seules", "Nur Symbole", "Solo icone", "Solo iconos", "Лише позначки",
             "Только метки", "Só ícones", "Yalnızca Simgeler"},
            kOff,
        }};
        constexpr std::array<Text, 4> kFxQualities{{
            {"Low", "Faible", "Niedrig", "Bassa", "Baja", "Низькі", "Низкие", "Baixa", "Düşük"},
            {"Medium", "Moyenne", "Mittel", "Media", "Media", "Середні", "Средние", "Média", "Orta"},
            {"High", "Élevée", "Hoch", "Alta", "Alta", "Високі", "Высокие", "Alta", "Yüksek"},
            {"Very High", "Très élevée", "Sehr hoch", "Molto alta", "Muy alta", "Дуже високі", "Очень высокие",
             "Muito alta", "Çok Yüksek"},
        }};
        // In the order of the game's languages (eLanguage), each in its own language.
        constexpr std::array<Text, 5> kLanguages{
            localization::Same("English"),  localization::Same("Français"), localization::Same("Deutsch"),
            localization::Same("Italiano"), localization::Same("Español"),
        };
        // In the order of mod_settings::kMapHeights.
        constexpr std::array<Text, mod_settings::kMapHeights.size()> kMapResolutions{
            localization::Same("540p"),
            localization::Same("720p"),
            localization::Same("900p"),
            Text{"Same as Screen", "Comme l'écran", "Wie der Bildschirm", "Come lo schermo", "Como la pantalla",
                 "Як в екрана", "Как у экрана", "Igual à tela", "Ekranla Aynı"},
        };
        // In the order of mod_settings::Menus.
        constexpr std::array<Text, 6> kMenuLanguages{
            Text{"Same as the Game", "Comme le jeu", "Wie das Spiel", "Come il gioco", "Como el juego", "Як у грі",
                 "Как в игре", "Igual ao jogo", "Oyunla Aynı"},
            localization::Same("English"),
            localization::Same("Українська"),
            localization::Same("Русский"),
            localization::Same("Português (Brasil)"),
            localization::Same("Türkçe"),
        };

        constexpr Text kAutomatic{"Automatic", "Automatique", "Automatisch", "Automatico", "Automático", "Автоматично",
                                  "Автоматически", "Automático", "Otomatik"};
        // In the order of mod_settings::Buttons.
        constexpr std::array<Text, 3> kButtonIcons{
            kAutomatic,
            localization::Same("Xbox"),
            localization::Same("PlayStation"),
        };
        // In the order of mod_settings::Minimaps.
        constexpr std::array<Text, 2> kMinimaps{{
            {"Simple", "Simplifiée", "Schlicht", "Semplice", "Sencillo", "Спрощена", "Упрощённая", "Simples", "Sade"},
            {"3D City", "Ville en 3D", "3D-Stadt", "Città in 3D", "Ciudad en 3D", "3D-місто", "3D-город", "Cidade em 3D",
             "3B Şehir"},
        }};
        // In the order of mod_settings::MinimapShades.
        constexpr std::array<Text, 3> kMinimapShades{{
            kAutomatic,
            {"Light", "Claires", "Hell", "Chiari", "Claros", "Світлі", "Светлые", "Claras", "Açık"},
            {"Dark", "Sombres", "Dunkel", "Scuri", "Oscuros", "Темні", "Тёмные", "Escuras", "Koyu"},
        }};

        constexpr Text kNeedsMouseAndKeyboard{
            "Not available while Gamepad is on, on the Controls tab.",
            "Indisponible quand Manette est activé dans l'onglet Commandes.",
            "Nicht verfügbar, solange Gamepad im Tab Steuerung an ist.",
            "Non disponibile se Controller è attivo nella scheda Comandi.",
            "No disponible si Mando está activado en la pestaña Controles.",
            "Недоступно, поки на вкладці «Керування» увімкнено геймпад.",
            "Недоступно, пока на вкладке «Управление» включён геймпад.",
            "Indisponível enquanto Controle estiver ativado na aba Controles.",
            "Kontroller sekmesinde Oyun Kumandası açıkken kullanılamaz.",
        };

        // --- Controls ---------------------------------------------------------------------------

        constexpr std::array kControlsOptions{
            Option{
                .label = {"Control Scheme", "Mode de contrôle", "Steuerung", "Schema di controllo",
                          "Esquema de control", "Схема керування", "Схема управления", "Esquema de controle",
                          "Kontrol Düzeni"},
                .kind = Kind::Choice,
                .get = key_bindings::CurrentScheme,
                .set = key_bindings::ApplyScheme,
                .restore = [] { key_bindings::ApplyScheme(0); },
                .count = key_bindings::SchemeCount,
                .choiceName = key_bindings::SchemeName,
            },
            // With a gamepad the camera no longer follows the mouse; the keys keep working.
            Option{
                .label = {"Gamepad", "Manette", "Gamepad", "Controller", "Mando", "Геймпад", "Геймпад", "Controle",
                          "Oyun Kumandası"},
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_nController); },
                .set = [](int value) { SetGamepad(value != 0); },
                .restore = [] { SetGamepad(false); },
            },
            Option{
                .label = {"Button Icons", "Icônes des boutons", "Tastensymbole", "Icone dei pulsanti", "Iconos de botones",
                          "Значки кнопок", "Значки кнопок", "Ícones dos botões", "Düğme Simgeleri"},
                .kind = Kind::Choice,
                .choices = kButtonIcons,
                .get = [] { return static_cast<int>(mod_settings::ButtonIcons()); },
                .set = [](int value) { mod_settings::SetButtonIcons(static_cast<mod_settings::Buttons>(value)); },
                .restore = [] { mod_settings::SetButtonIcons(mod_settings::Buttons::Automatic); },
            },
        };

        constexpr std::array kControlsSections{
            Section{{"CONTROLS", "COMMANDES", "STEUERUNG", "COMANDI", "CONTROLES", "КЕРУВАННЯ",
                     "УПРАВЛЕНИЕ", "CONTROLES", "KONTROLLER"}, kControlsOptions},
        };

        // --- Mouse ------------------------------------------------------------------------------

        constexpr std::array kMouseLookOptions{
            Option{
                .label = {"Sensitivity", "Sensibilité", "Empfindlichkeit", "Sensibilità", "Sensibilidad",
                          "Чутливість", "Чувствительность", "Sensibilidade", "Hassasiyet"},
                .description = {
                    "How fast the camera turns when you move the mouse.",
                    "Vitesse de rotation de la caméra quand vous bougez la souris.",
                    "Wie schnell sich die Kamera dreht, wenn du die Maus bewegst.",
                    "Quanto velocemente ruota la visuale quando muovi il mouse.",
                    "Lo rápido que gira la cámara al mover el ratón.",
                    "Як швидко обертається камера, коли ви рухаєте мишею.",
                    "Как быстро поворачивается камера, когда вы двигаете мышью.",
                    "A velocidade com que a câmera gira quando você move o mouse.",
                    "Fareyi hareket ettirdiğinizde kameranın ne kadar hızlı döndüğü.",
                },
                .kind = Kind::Slider,
                .get = [] { return ToStep(CCamera::m_fMouseAccelHorzntal, kMouseSensitivityMin, kMouseSensitivityMax); },
                .set = [](int step) {
                    CCamera::m_fMouseAccelHorzntal = FromStep(step, kMouseSensitivityMin, kMouseSensitivityMax);
                },
                .restore = [] { CCamera::m_fMouseAccelHorzntal = kDefaultMouseSensitivity; },
            },
            Option{
                .label = {"Invert Vertical Look", "Inverser l'axe vertical", "Vertikale Achse umkehren",
                          "Inverti asse verticale", "Invertir eje vertical", "Інверсія по вертикалі",
                          "Инверсия по вертикали", "Inverter eixo vertical", "Dikey Bakışı Ters Çevir"},
                .description = {
                    "Moving the mouse forward looks down instead of up.",
                    "Pousser la souris vers l'avant fait regarder vers le bas au lieu du haut.",
                    "Die Maus nach vorn zu bewegen, lässt dich nach unten statt nach oben schauen.",
                    "Spingendo il mouse in avanti guardi in basso invece che in alto.",
                    "Al mover el ratón hacia delante, la cámara mira hacia abajo en vez de hacia arriba.",
                    "Рух миші вперед опускає погляд, а не піднімає.",
                    "Движение мыши вперёд опускает взгляд, а не поднимает.",
                    "Mover o mouse para a frente faz olhar para baixo em vez de para cima.",
                    "Fareyi ileri itmek yukarı yerine aşağı bakmanızı sağlar.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(CMenuManager::bInvertMouseY); },
                .set = [](int value) { CMenuManager::bInvertMouseY = value != 0; },
                .restore = [] { CMenuManager::bInvertMouseY = false; },
            },
        };

        constexpr std::array kMouseVehicleOptions{
            Option{
                .label = {"Steer With Mouse", "Conduite à la souris", "Mit der Maus lenken", "Guida con il mouse",
                          "Conducir con el ratón", "Кермувати мишею", "Руление мышью", "Dirigir com o mouse",
                          "Fare ile Direksiyon"},
                .description = {
                    "Steer cars and bikes with the mouse instead of the keys.",
                    "Dirigez les voitures et les motos avec la souris plutôt qu'avec les touches.",
                    "Lenke Autos und Motorräder mit der Maus statt mit den Tasten.",
                    "Guida auto e moto con il mouse invece che con i tasti.",
                    "Dirige coches y motos con el ratón en lugar de las teclas.",
                    "Кермувати автомобілями й мотоциклами мишею, а не клавішами.",
                    "Управлять машинами и мотоциклами мышью, а не клавишами.",
                    "Dirija carros e motos com o mouse em vez das teclas.",
                    "Arabaları ve motosikletleri tuşlar yerine fareyle yönlendirin.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(CVehicle::m_bEnableMouseSteering); },
                .set = [](int value) { CVehicle::m_bEnableMouseSteering = value != 0; },
                .restore = [] { CVehicle::m_bEnableMouseSteering = false; },
                .note = kNeedsMouseAndKeyboard,
                .available = MouseAndKeyboard,
            },
            Option{
                .label = {"Fly With Mouse", "Pilotage à la souris", "Mit der Maus fliegen", "Volo con il mouse",
                          "Volar con el ratón", "Літати мишею", "Полёт с мышью", "Voar com o mouse", "Fare ile Uçuş"},
                .description = {
                    "Fly planes and helicopters with the mouse.",
                    "Pilotez les avions et les hélicoptères avec la souris.",
                    "Steuere Flugzeuge und Hubschrauber mit der Maus.",
                    "Pilota aerei ed elicotteri con il mouse.",
                    "Pilota aviones y helicópteros con el ratón.",
                    "Керувати літаками й вертольотами мишею.",
                    "Управлять самолётами и вертолётами мышью.",
                    "Pilote aviões e helicópteros com o mouse.",
                    "Uçakları ve helikopterleri fareyle kullanın.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(CVehicle::m_bEnableMouseFlying); },
                .set = [](int value) { CVehicle::m_bEnableMouseFlying = value != 0; },
                .restore = [] { CVehicle::m_bEnableMouseFlying = true; },
                .note = kNeedsMouseAndKeyboard,
                .available = MouseAndKeyboard,
            },
        };

        constexpr std::array kMouseSections{
            Section{{"LOOK", "VUE", "KAMERA", "VISUALE", "CÁMARA", "КАМЕРА", "КАМЕРА", "CÂMERA",
                     "BAKIŞ"}, kMouseLookOptions},
            Section{{"VEHICLES", "VÉHICULES", "FAHRZEUGE", "VEICOLI", "VEHÍCULOS", "ТРАНСПОРТ",
                     "ТРАНСПОРТ", "VEÍCULOS", "ARAÇLAR"}, kMouseVehicleOptions},
        };

        // --- Game -------------------------------------------------------------------------------

        constexpr std::array kStartMenus{
            Text{localization::Same("Panorama", "Панорама", "Панорама")},
            Text{"Simple", "Simple", "Schlicht", "Semplice", "Sencillo", "Просте", "Простое", "Simples", "Basit"},
        };

        constexpr std::array kHudOptions{
            Option{
                .label = localization::Same("HUD"),
                .description = {
                    "Show health, money, weapons and the radar while playing.",
                    "Affiche la santé, l'argent, les armes et le radar pendant le jeu.",
                    "Zeigt Gesundheit, Geld, Waffen und das Radar beim Spielen.",
                    "Mostra salute, denaro, armi e radar durante il gioco.",
                    "Muestra la salud, el dinero, las armas y el radar durante el juego.",
                    "Показувати під час гри здоров'я, гроші, зброю та радар.",
                    "Показывать во время игры здоровье, деньги, оружие и радар.",
                    "Mostra a vida, o dinheiro, as armas e o radar durante o jogo.",
                    "Oynarken can, para, silahlar ve radarı gösterir.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowHud); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowHud = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowHud = true; },
            },
            Option{
                .label = localization::Same("Radar", "Радар", "Радар"),
                .description = {
                    "What the radar shows: the map with blips, the blips only, or nothing.",
                    "Ce qu'affiche le radar\u00A0: la carte avec les icônes, les icônes seules, ou rien.",
                    "Was das Radar zeigt: die Karte mit Symbolen, nur die Symbole oder nichts.",
                    "Cosa mostra il radar: la mappa con le icone, solo le icone o niente.",
                    "Lo que muestra el radar: el mapa con iconos, solo los iconos o nada.",
                    "Що показує радар: карту з позначками, лише позначки чи нічого.",
                    "Что показывает радар: карту с метками, только метки или ничего.",
                    "O que o radar mostra: o mapa com ícones, só os ícones ou nada.",
                    "Radarda ne gösterileceği: harita ve simgeler, yalnızca simgeler veya kapalı.",
                },
                .kind = Kind::Choice,
                .choices = kRadarModes,
                .get = [] { return FrontEndMenuManager.m_nPrefsRadarMode; },
                .set = [](int value) { FrontEndMenuManager.m_nPrefsRadarMode = value; },
                .restore = [] { FrontEndMenuManager.m_nPrefsRadarMode = 0; },
            },
            Option{
                .label = {"Minimap", "Mini-carte", "Minikarte", "Minimappa", "Minimapa", "Мінікарта", "Мини-карта",
                          "Minimapa", "Mini Harita"},
                .description = {
                    "How the map in the corner looks: only land, water and roads in plain colors, or the 3D city.",
                    "L'aspect de la carte dans le coin\u00A0: seulement la terre, l'eau et les routes en couleurs unies, "
                    "ou la ville en 3D.",
                    "Wie die Karte in der Ecke aussieht: nur Land, Wasser und Straßen in schlichten Farben oder die "
                    "3D-Stadt.",
                    "L'aspetto della mappa nell'angolo: solo terra, acqua e strade in tinta unita, o la città in 3D.",
                    "El aspecto del mapa de la esquina: solo tierra, agua y carreteras en colores lisos, o la ciudad "
                    "en 3D.",
                    "Який вигляд має карта в кутку: лише земля, вода й дороги в простих кольорах або 3D-місто.",
                    "Как выглядит карта в углу: только земля, вода и дороги в простых цветах или 3D-город.",
                    "Como é o mapa no canto: só terra, água e ruas em cores lisas, ou a cidade em 3D.",
                    "Köşedeki haritanın görünümü: düz renklerle yalnızca kara, su ve yollar veya 3B şehir.",
                },
                .kind = Kind::Choice,
                .choices = kMinimaps,
                .get = [] { return static_cast<int>(mod_settings::Minimap()); },
                .set = [](int value) { mod_settings::SetMinimap(static_cast<mod_settings::Minimaps>(value)); },
                .restore = [] { mod_settings::SetMinimap(mod_settings::Minimaps::Simple); },
            },
            Option{
                .label = {"Minimap Colors", "Couleurs de la mini-carte", "Farben der Minikarte", "Colori della minimappa",
                          "Colores del minimapa", "Кольори мінікарти", "Цвета мини-карты", "Cores do minimapa",
                          "Mini Harita Renkleri"},
                .description = {
                    "The colors of the simple minimap. Automatic is light by day and dark at night.",
                    "Les couleurs de la mini-carte simplifiée. Automatique\u00A0: claires le jour et sombres la nuit.",
                    "Die Farben der schlichten Minikarte. Automatisch ist am Tag hell und in der Nacht dunkel.",
                    "I colori della minimappa semplice. Automatico: chiari di giorno e scuri di notte.",
                    "Los colores del minimapa sencillo. Automático: claros de día y oscuros de noche.",
                    "Кольори спрощеної мінікарти. Автоматично: удень світлі, уночі темні.",
                    "Цвета упрощённой мини-карты. Автоматически: днём светлые, ночью тёмные.",
                    "As cores do minimapa simples. Automático: claras de dia e escuras à noite.",
                    "Sade mini haritanın renkleri. Otomatik: gündüz açık, gece koyu.",
                },
                .kind = Kind::Choice,
                .choices = kMinimapShades,
                .get = [] { return static_cast<int>(mod_settings::MinimapShade()); },
                .set = [](int value) { mod_settings::SetMinimapShade(static_cast<mod_settings::MinimapShades>(value)); },
                .restore = [] { mod_settings::SetMinimapShade(mod_settings::MinimapShades::Automatic); },
                .available = [] { return mod_settings::Minimap() == mod_settings::Minimaps::Simple; },
                .unavailable = {
                    "Only for the simple minimap.",
                    "Seulement pour la mini-carte simplifiée.",
                    "Nur für die schlichte Minikarte.",
                    "Solo per la minimappa semplice.",
                    "Solo para el minimapa sencillo.",
                    "Лише для спрощеної мінікарти.",
                    "Только для упрощённой мини-карты.",
                    "Só para o minimapa simples.",
                    "Yalnızca sade mini harita için.",
                },
            },
            Option{
                .label = {"Subtitles", "Sous-titres", "Untertitel", "Sottotitoli", "Subtítulos", "Субтитри",
                          "Субтитры", "Legendas", "Altyazılar"},
                .description = {
                    "Show what characters say as text.",
                    "Affiche les dialogues des personnages sous forme de texte.",
                    "Zeigt, was die Figuren sagen, als Text.",
                    "Mostra come testo ciò che dicono i personaggi.",
                    "Muestra como texto lo que dicen los personajes.",
                    "Показувати текстом те, що кажуть персонажі.",
                    "Показывать текстом то, что говорят персонажи.",
                    "Mostra em texto o que os personagens dizem.",
                    "Karakterlerin konuşmalarını metin olarak gösterir.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowSubtitles); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowSubtitles = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowSubtitles = false; },
            },
            Option{
                .label = {"Map Legend", "Légende de la carte", "Kartenlegende", "Legenda della mappa",
                          "Leyenda del mapa", "Легенда карти", "Легенда карты", "Legenda do mapa", "Harita Lejantı"},
                .description = {
                    "Show the list of map icons next to the map in the pause menu.",
                    "Affiche la liste des icônes à côté de la carte du menu pause.",
                    "Zeigt die Liste der Kartensymbole neben der Karte im Pausenmenü.",
                    "Mostra l'elenco delle icone accanto alla mappa nel menu di pausa.",
                    "Muestra la lista de iconos junto al mapa del menú de pausa.",
                    "Показувати список значків поруч із картою в меню паузи.",
                    "Показывать список значков рядом с картой в меню паузы.",
                    "Mostra a lista de ícones ao lado do mapa no menu de pausa.",
                    "Duraklatma menüsündeki haritanın yanında simge listesini gösterir.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowLegends); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowLegends = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowLegends = false; },
            },
            Option{
                .label = {"Map Fog", "Brouillard de la carte", "Nebel auf der Karte", "Nebbia sulla mappa",
                          "Niebla en el mapa", "Туман на карті", "Туман на карте", "Névoa do mapa", "Harita Sisi"},
                .description = {
                    "Fog hides the places where you have never been. Turn it off to see the whole map.",
                    "Le brouillard cache les lieux où vous n'êtes jamais allé. Désactivez-le pour voir toute la carte.",
                    "Nebel verbirgt die Orte, an denen du noch nie warst. Schalte ihn aus, um die ganze Karte zu sehen.",
                    "La nebbia nasconde i luoghi dove non sei mai stato. Disattivala per vedere tutta la mappa.",
                    "La niebla oculta los lugares en los que nunca has estado. Desactívala para ver todo el mapa.",
                    "Туман ховає місця, де ви ще не були. Вимкніть його, щоб бачити всю карту.",
                    "Туман скрывает места, где вы ещё не были. Выключите его, чтобы видеть всю карту.",
                    "A névoa esconde os lugares onde você nunca esteve. Desative para ver o mapa inteiro.",
                    "Sis, henüz gitmediğiniz yerleri gizler. Tüm haritayı görmek için kapatın.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(mod_settings::MapFog()); },
                .set = [](int value) { mod_settings::SetMapFog(value != 0); },
                .restore = [] { mod_settings::SetMapFog(true); },
            },
            Option{
                .label = {"Start Menu", "Menu de démarrage", "Startmenü", "Menu iniziale", "Menú de inicio",
                          "Стартове меню", "Стартовое меню", "Menu inicial", "Başlangıç Menüsü"},
                .description = {
                    "What is behind the start menu: a living town, or a plain background. The plain one opens sooner "
                    "and runs at more frames per second.",
                    "Ce qu'il y a derrière le menu de démarrage\u00A0: une ville animée ou un fond uni. Le fond uni "
                    "s'ouvre plus vite et tourne à plus d'images par seconde.",
                    "Was hinter dem Startmenü liegt: eine belebte Stadt oder ein schlichter Hintergrund. Der schlichte "
                    "öffnet sich schneller und läuft mit mehr Bildern pro Sekunde.",
                    "Cosa c'è dietro il menu iniziale: una città viva o uno sfondo semplice. Quello semplice si apre "
                    "prima e gira a più fotogrammi al secondo.",
                    "Lo que hay detrás del menú de inicio: una ciudad viva o un fondo sencillo. El sencillo se abre "
                    "antes y funciona a más fotogramas por segundo.",
                    "Що видно за стартовим меню: живе місто чи просте тло. Просте відкривається швидше й дає більше "
                    "кадрів за секунду.",
                    "Что видно за стартовым меню: живой город или простой фон. Простое открывается быстрее и даёт "
                    "больше кадров в секунду.",
                    "O que fica atrás do menu inicial: uma cidade viva ou um fundo simples. O simples abre mais "
                    "rápido e roda com mais quadros por segundo.",
                    "Başlangıç menüsünün arkasında ne görüneceği: canlı bir şehir veya sade bir arka plan. Sade olan "
                    "daha hızlı açılır ve daha yüksek FPS verir.",
                },
                .kind = Kind::Choice,
                .choices = kStartMenus,
                .get = [] { return mod_settings::Panorama() ? 0 : 1; },
                .set = [](int value) { mod_settings::SetPanorama(value == 0); },
                .restore = [] { mod_settings::SetPanorama(true); },
            },
        };

        constexpr std::array kGalleryOptions{
            Option{
                .label = {"Store Gallery Photos", "Enregistrer les photos", "Fotos speichern",
                          "Salva foto nella galleria", "Guardar fotos en la galería", "Зберігати фото в галерею",
                          "Сохранять фото в галерею", "Guardar fotos da galeria", "Galeri Fotoğraflarını Kaydet"},
                .description = {
                    "Keep the pictures taken with the in-game camera in the Gallery folder.",
                    "Conserve les photos prises avec l'appareil du jeu dans le dossier Gallery.",
                    "Speichert die Bilder der Kamera im Spiel im Ordner Gallery.",
                    "Conserva le foto scattate con la fotocamera del gioco nella cartella Gallery.",
                    "Guarda las fotos hechas con la cámara del juego en la carpeta Gallery.",
                    "Зберігати знімки, зроблені камерою в грі, у папці Gallery.",
                    "Сохранять снимки, сделанные камерой в игре, в папке Gallery.",
                    "Guarda na pasta Gallery as fotos tiradas com a câmera do jogo.",
                    "Oyun içi kamerayla çekilen fotoğrafları Gallery klasöründe saklar.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsSavePhotos); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsSavePhotos = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsSavePhotos = true; },
            },
        };

        // In the order of mod_settings::Autosaves.
        constexpr std::array<Text, 5> kAutosaveTimes{
            kOff,
            Text{"After Missions", "Après les missions", "Nach Missionen", "Dopo le missioni", "Tras las misiones",
                 "Після місій", "После миссий", "Após as missões", "Görevlerden Sonra"},
            localization::Same("5 min", "5 хв", "5 мин", "5 min", "5 dk"),
            localization::Same("10 min", "10 хв", "10 мин", "10 min", "10 dk"),
            localization::Same("30 min", "30 хв", "30 мин", "30 min", "30 dk"),
        };

        constexpr std::array kSavingOptions{
            Option{
                .label = {"Autosave", "Sauvegarde auto", "Autosave", "Salvataggio auto", "Autoguardado",
                          "Автозбереження", "Автосохранение", "Salvamento automático", "Otomatik Kayıt"},
                .description = {
                    "Saves by itself after each mission, and with a time also that often. It waits until you stand in "
                    "the street and nothing is going on, and has its own place in Load Game.",
                    "Sauvegarde automatiquement après chaque mission et, avec une durée, aussi à cet intervalle. Attend "
                    "que vous soyez à pied dans la rue, au calme, et a sa propre place dans Charger une partie.",
                    "Speichert nach jeder Mission von selbst, und mit einer Zeit auch in diesem Abstand. Wartet, bis du "
                    "auf der Straße stehst und nichts los ist, und hat einen eigenen Platz in Spiel laden.",
                    "Salva da solo dopo ogni missione e, con un tempo, anche a quell'intervallo. Aspetta che tu sia a "
                    "piedi in strada e che sia tutto tranquillo, e ha un posto suo in Carica partita.",
                    "Guarda solo tras cada misión y, con un tiempo, también con esa frecuencia. Espera a que estés a "
                    "pie en la calle y no pase nada, y tiene su propio lugar en Cargar partida.",
                    "Гра зберігається сама після кожної місії, а з вибраним часом ще й так часто. Чекає, доки ви "
                    "стоятимете на вулиці й нічого не відбуватиметься, і має своє місце в Завантажити гру.",
                    "Игра сохраняется сама после каждой миссии, а с выбранным временем ещё и так часто. Ждёт, пока вы "
                    "будете стоять на улице и ничего не будет происходить, и имеет своё место в Загрузить игру.",
                    "Salva sozinho após cada missão e, com um tempo, também nesse intervalo. Espera você estar a pé na "
                    "rua, sem nada acontecendo, e tem um lugar próprio em Carregar jogo.",
                    "Her görevden sonra, süre seçilirse ayrıca o aralıkla kendiliğinden kaydeder. Sokakta ayakta "
                    "durmanızı ve ortalığın sakin olmasını bekler; Oyun Yükle'de kendi yeri vardır.",
                },
                .kind = Kind::Choice,
                .choices = kAutosaveTimes,
                .get = [] { return static_cast<int>(mod_settings::Autosave()); },
                .set = [](int value) { mod_settings::SetAutosave(static_cast<mod_settings::Autosaves>(value)); },
                .restore = [] { mod_settings::SetAutosave(mod_settings::Autosaves::Off); },
            },
        };

        constexpr std::array kGameSections{
            Section{{"SAVING", "SAUVEGARDE", "SPEICHERN", "SALVATAGGIO", "GUARDADO", "ЗБЕРЕЖЕННЯ", "СОХРАНЕНИЕ",
                     "SALVAMENTO", "KAYIT"}, kSavingOptions},
            Section{{"INTERFACE", "INTERFACE", "OBERFLÄCHE", "INTERFACCIA", "INTERFAZ", "ІНТЕРФЕЙС",
                     "ИНТЕРФЕЙС", "INTERFACE", "ARAYÜZ"}, kHudOptions},
            Section{{"GALLERY", "GALERIE", "GALERIE", "GALLERIA", "GALERÍA", "ГАЛЕРЕЯ", "ГАЛЕРЕЯ",
                     "GALERIA", "GALERİ"}, kGalleryOptions},
        };

        // --- Graphics ---------------------------------------------------------------------------

        // For options that restart Direct3D.
        constexpr Text kNeedsApplying{
            "Press Enter to apply. The screen goes black for a moment.",
            "Appuyez sur Entrée pour appliquer. L'écran devient noir un instant.",
            "Zum Übernehmen die Eingabetaste drücken. Der Bildschirm wird kurz schwarz.",
            "Premi Invio per applicare. Lo schermo diventa nero per un momento.",
            "Pulsa Intro para aplicar. La pantalla se queda en negro un momento.",
            "Натисніть Enter, щоб застосувати. Екран на мить стане чорним.",
            "Нажмите Enter, чтобы применить. Экран на мгновение станет чёрным.",
            "Pressione Enter para aplicar. A tela fica preta por um instante.",
            "Uygulamak için Enter'a basın. Ekran kısa bir süre kararır.",
        };

        constexpr std::array kScreenOptions{
            Option{
                .label = {"Resolution", "Résolution", "Auflösung", "Risoluzione", "Resolución",
                          "Роздільна здатність", "Разрешение", "Resolução", "Çözünürlük"},
                .description = {
                    "The size of the picture in pixels. Your screen's own resolution looks sharpest.",
                    "La taille de l'image en pixels. La résolution native de l'écran est la plus nette.",
                    "Die Größe des Bildes in Pixeln. Am schärfsten ist die eigene Auflösung des Bildschirms.",
                    "La dimensione dell'immagine in pixel. La risoluzione nativa dello schermo è la più nitida.",
                    "El tamaño de la imagen en píxeles. La resolución nativa de la pantalla es la más nítida.",
                    "Розмір зображення в пікселях. Найчіткіша та, що збігається з роздільною здатністю екрана.",
                    "Размер изображения в пикселях. Чётче всего то, что совпадает с разрешением экрана.",
                    "O tamanho da imagem em pixels. A resolução da sua própria tela fica mais nítida.",
                    "Görüntünün piksel cinsinden boyutu. Ekranınızın kendi çözünürlüğü en net görüntüyü verir.",
                },
                .kind = Kind::Choice,
                .get = video_settings::PickedResolution,
                .set = video_settings::PickResolution,
                // The game has no default resolution: restoring keeps the one in use, as the stock menu does.
                .restore = video_settings::CancelResolution,
                .note = kNeedsApplying,
                .available = [] { return video_settings::ResolutionCount() > 1 && !video_settings::IsWindowSetByMod(); },
                .unavailable = {
                    "The mod Windowed Mode sets the size of the window. Alt+Enter changes it.",
                    "Le mod Windowed Mode règle la taille de la fenêtre. Alt+Entrée la change.",
                    "Die Mod Windowed Mode bestimmt die Größe des Fensters. Alt+Enter ändert sie.",
                    "La mod Windowed Mode decide la dimensione della finestra. Alt+Invio la cambia.",
                    "El mod Windowed Mode decide el tamaño de la ventana. Alt+Intro lo cambia.",
                    "Розмір вікна задає мод Windowed Mode. Змінити його можна через Alt+Enter.",
                    "Размер окна задаёт мод Windowed Mode. Изменить его можно через Alt+Enter.",
                    "O mod Windowed Mode define o tamanho da janela. Alt+Enter muda isso.",
                    "Pencere boyutunu Windowed Mode modu belirler. Alt+Enter ile değiştirebilirsiniz.",
                },
                .count = video_settings::ResolutionCount,
                .choiceName = video_settings::ResolutionLabel,
                .pending = video_settings::IsResolutionPending,
                .apply = video_settings::ApplyResolution,
                .cancel = video_settings::CancelResolution,
            },
            Option{
                .label = {"Brightness", "Luminosité", "Helligkeit", "Luminosità", "Brillo", "Яскравість", "Яркость",
                          "Brilho", "Parlaklık"},
                .description = {
                    "How bright the picture is. 5 is the game's normal look.",
                    "La luminosité de l'image. 5 est l'aspect normal du jeu.",
                    "Wie hell das Bild ist. 5 ist das normale Aussehen des Spiels.",
                    "Quanto è luminosa l'immagine. 5 è l'aspetto normale del gioco.",
                    "Lo luminosa que es la imagen. 5 es el aspecto normal del juego.",
                    "Наскільки яскраве зображення. 5 – звичайний вигляд гри.",
                    "Насколько яркое изображение. 5 – обычный вид игры.",
                    "O brilho da imagem. 5 é o visual normal do jogo.",
                    "Görüntünün parlaklığı. 5, oyunun normal görünümüdür.",
                },
                .kind = Kind::Slider,
                .get = BrightnessStep,
                .set = SetBrightnessStep,
                .restore = [] { FrontEndMenuManager.m_nPrefsBrightness = brightness::kNormal; },
            },
            Option{
                .label = {"Widescreen", "Écran large", "Breitbild", "Widescreen", "Panorámico", "Широкий екран",
                          "Широкий экран", "Tela larga", "Geniş Ekran"},
                .description = {
                    "The game's own widescreen mode.",
                    "Le mode écran large du jeu.",
                    "Der Breitbildmodus des Spiels.",
                    "La modalità widescreen del gioco.",
                    "El modo panorámico del propio juego.",
                    "Власний широкоекранний режим гри.",
                    "Собственный широкоэкранный режим игры.",
                    "O modo de tela larga do próprio jogo.",
                    "Oyunun kendi geniş ekran modu.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsUseWideScreen); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsUseWideScreen = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsUseWideScreen = false; },
            },
        };

        constexpr std::array kQualityOptions{
            Option{
                .label = {"Draw Distance", "Distance d'affichage", "Sichtweite", "Distanza visiva",
                          "Distancia de dibujado", "Дальність промальовування", "Дальность прорисовки",
                          "Distância de visão", "Çizim Mesafesi"},
                .description = {
                    "How far away buildings and objects stay detailed.",
                    "Jusqu'à quelle distance les bâtiments et les objets restent détaillés.",
                    "Wie weit entfernt Gebäude und Objekte detailliert bleiben.",
                    "Fino a che distanza edifici e oggetti restano dettagliati.",
                    "Hasta qué distancia los edificios y objetos mantienen el detalle.",
                    "На якій відстані будівлі й об'єкти лишаються деталізованими.",
                    "На каком расстоянии здания и объекты остаются детальными.",
                    "Até que distância os prédios e objetos mantêm os detalhes.",
                    "Binaların ve nesnelerin ne kadar uzakta ayrıntılı görüneceği.",
                },
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_fPrefsLOD, kDrawDistanceMin, kDrawDistanceMax); },
                .set = [](int step) { SetDrawDistance(FromStep(step, kDrawDistanceMin, kDrawDistanceMax)); },
                .restore = [] { SetDrawDistance(kDefaultDrawDistance); },
            },
            Option{
                .label = {"Visual Effects", "Effets visuels", "Visuelle Effekte", "Effetti visivi",
                          "Efectos visuales", "Візуальні ефекти", "Визуальные эффекты", "Efeitos visuais",
                          "Görsel Efektler"},
                .description = {
                    "Detail of effects such as smoke, fire, sparks and water.",
                    "Détail des effets comme la fumée, le feu, les étincelles et l'eau.",
                    "Detailgrad von Effekten wie Rauch, Feuer, Funken und Wasser.",
                    "Dettaglio di effetti come fumo, fuoco, scintille e acqua.",
                    "Detalle de efectos como el humo, el fuego, las chispas y el agua.",
                    "Деталізація ефектів: диму, вогню, іскор і води.",
                    "Детализация эффектов: дыма, огня, искр и воды.",
                    "O detalhe de efeitos como fumaça, fogo, faíscas e água.",
                    "Duman, ateş, kıvılcım ve su gibi efektlerin ayrıntı düzeyi.",
                },
                .kind = Kind::Choice,
                .choices = kFxQualities,
                .get = [] { return static_cast<int>(g_fx.GetFxQuality()); },
                .set = [](int value) { g_fx.SetFxQuality(static_cast<FxQuality_e>(value)); },
                .restore = [] { g_fx.SetFxQuality(FXQUALITY_HIGH); },
            },
            Option{
                .label = {"Anti-Aliasing", "Anticrénelage", "Kantenglättung", "Anti-aliasing", "Antialiasing",
                          "Згладжування", "Сглаживание", "Anti-aliasing", "Kenar Yumuşatma"},
                .description = {
                    "Smooths jagged edges. Higher levels look better and need a faster graphics card.",
                    "Lisse les bords crénelés. Les niveaux élevés sont plus beaux mais demandent une carte "
                    "graphique plus rapide.",
                    "Glättet gezackte Kanten. Höhere Stufen sehen besser aus und brauchen eine schnellere "
                    "Grafikkarte.",
                    "Smussa i bordi seghettati. I livelli più alti sono migliori ma richiedono una scheda "
                    "grafica più veloce.",
                    "Suaviza los bordes dentados. Los niveles altos se ven mejor y necesitan una tarjeta "
                    "gráfica más rápida.",
                    "Згладжує зубчасті краї. Вищі рівні виглядають краще, але потребують швидшої відеокарти.",
                    "Сглаживает зубчатые края. Высокие уровни выглядят лучше, но требуют более быстрой видеокарты.",
                    "Suaviza as bordas serrilhadas. Níveis mais altos ficam melhores e exigem uma placa de vídeo "
                    "mais rápida.",
                    "Tırtıklı kenarları yumuşatır. Daha yüksek seviyeler daha iyi görünür ancak daha güçlü ekran "
                    "kartı gerektirir.",
                },
                .kind = Kind::Choice,
                .get = video_settings::PickedAntiAliasing,
                .set = video_settings::PickAntiAliasing,
                .restore = [] {
                    video_settings::PickAntiAliasing(0);
                    // Applying restarts Direct3D, so only when the level really changes.
                    if (video_settings::IsAntiAliasingPending())
                    {
                        video_settings::ApplyAntiAliasing();
                    }
                },
                .note = kNeedsApplying,
                .available = [] { return video_settings::AntiAliasingCount() > 1; },
                .count = video_settings::AntiAliasingCount,
                .choiceName = [](int value) {
                    return value == 0 ? std::string(localization::Tr(kOff)) : std::to_string(value);
                },
                .pending = video_settings::IsAntiAliasingPending,
                .apply = video_settings::ApplyAntiAliasing,
                .cancel = video_settings::CancelAntiAliasing,
            },
            Option{
                .label = {"Mip Mapping", "Mip-mapping", "Mip-Mapping", "Mip mapping", "Mip mapping",
                          "MIP-текстурування", "MIP-текстурирование", "Mip mapping", "Mip Mapping"},
                .description = {
                    "Smooths textures in the distance.",
                    "Adoucit les textures au loin.",
                    "Glättet Texturen in der Ferne.",
                    "Ammorbidisce le texture in lontananza.",
                    "Suaviza las texturas a lo lejos.",
                    "Згладжує текстури вдалині.",
                    "Сглаживает текстуры вдали.",
                    "Suaviza as texturas ao longe.",
                    "Uzaktaki dokuları yumuşatır.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsMipMapping); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsMipMapping = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsMipMapping = true; },
                .note = {
                    "Applies after restarting the game.",
                    "S'applique après le redémarrage du jeu.",
                    "Wirkt nach einem Neustart des Spiels.",
                    "Si applica dopo il riavvio del gioco.",
                    "Se aplica al reiniciar el juego.",
                    "Набуде чинності після перезапуску гри.",
                    "Вступит в силу после перезапуска игры.",
                    "Vale depois de reiniciar o jogo.",
                    "Oyunu yeniden başlattıktan sonra geçerli olur.",
                },
            },
        };

        constexpr std::array kPerformanceOptions{
            Option{
                .label = {"Frame Limiter", "Limiteur d'images", "Bildratenbegrenzung", "Limitatore di fotogrammi",
                          "Limitador de fotogramas", "Обмеження кадрів", "Ограничение кадров", "Limitador de quadros",
                          "Kare Sınırlayıcı"},
                .description = {
                    "Caps the frame rate. Parts of the game were made for the cap and misbehave without it.",
                    "Plafonne la fréquence d'images. Certaines parties du jeu ont été conçues pour cette limite "
                    "et fonctionnent mal sans elle.",
                    "Begrenzt die Bildrate. Teile des Spiels wurden für diese Grenze gemacht und funktionieren "
                    "ohne sie fehlerhaft.",
                    "Limita la frequenza dei fotogrammi. Alcune parti del gioco sono state create per questo "
                    "limite e senza di esso non funzionano bene.",
                    "Limita la tasa de fotogramas. Partes del juego se hicieron para ese límite y fallan sin él.",
                    "Обмежує частоту кадрів. Частина гри розрахована на це обмеження й без нього працює неправильно.",
                    "Ограничивает частоту кадров. Часть игры рассчитана на это ограничение и без него работает неправильно.",
                    "Limita os quadros por segundo. Partes do jogo foram feitas para esse limite e falham sem ele.",
                    "Kare hızını sınırlar. Oyunun bazı kısımları bu sınıra göre yapılmıştır ve kapalıyken hatalı "
                    "çalışabilir.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsVsync); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsVsync = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsVsync = true; },
            },
            Option{
                .label = {"Map Resolution", "Résolution de la carte", "Kartenauflösung", "Risoluzione della mappa",
                          "Resolución del mapa", "Роздільність карти", "Разрешение карты", "Resolução do mapa",
                          "Harita Çözünürlüğü"},
                .description = {
                    "Choose less if the 3D map is slow on your PC. The map gets softer, names and icons stay sharp.",
                    "Réduisez-la si la carte 3D est lente sur votre PC. La carte devient plus floue, les noms et les "
                    "icônes restent nets.",
                    "Wähle weniger, wenn die 3D-Karte auf deinem PC langsam ist. Die Karte wird weicher, Namen und "
                    "Symbole bleiben scharf.",
                    "Riducila se la mappa 3D è lenta sul tuo PC. La mappa diventa più morbida, nomi e icone restano "
                    "nitidi.",
                    "Redúcela si el mapa 3D va lento en tu PC. El mapa se ve más suave; los nombres y los iconos siguen "
                    "nítidos.",
                    "Оберіть меншу, якщо 3D-карта на вашому ПК гальмує. Карта стане м'якшою, назви й значки лишаться "
                    "чіткими.",
                    "Выберите меньшее, если 3D-карта на вашем ПК тормозит. Карта станет мягче, названия и значки "
                    "останутся чёткими.",
                    "Escolha menos se o mapa 3D estiver lento no seu PC. O mapa fica mais suave, mas nomes e ícones "
                    "continuam nítidos.",
                    "3B harita bilgisayarınızda yavaşsa daha düşük bir değer seçin. Harita yumuşar, adlar ve "
                    "simgeler net kalır.",
                },
                .kind = Kind::Choice,
                .choices = kMapResolutions,
                .get = [] {
                    const auto& heights = mod_settings::kMapHeights;
                    return static_cast<int>(std::ranges::find(heights, mod_settings::MapHeight()) - heights.begin());
                },
                .set = [](int value) {
                    mod_settings::SetMapHeight(mod_settings::kMapHeights[static_cast<std::size_t>(value)]);
                },
                .restore = [] { mod_settings::SetMapHeight(0); },
            },
        };

        constexpr std::array kGraphicsSections{
            Section{{"SCREEN", "ÉCRAN", "BILDSCHIRM", "SCHERMO", "PANTALLA", "ЕКРАН", "ЭКРАН", "TELA",
                     "EKRAN"}, kScreenOptions},
            Section{{"QUALITY", "QUALITÉ", "QUALITÄT", "QUALITÀ", "CALIDAD", "ЯКІСТЬ", "КАЧЕСТВО",
                     "QUALIDADE", "KALİTE"}, kQualityOptions},
            Section{{"PERFORMANCE", "PERFORMANCES", "LEISTUNG", "PRESTAZIONI", "RENDIMIENTO", "ШВИДКОДІЯ",
                     "БЫСТРОДЕЙСТВИЕ", "DESEMPENHO", "PERFORMANS"}, kPerformanceOptions},
        };

        // --- Audio ------------------------------------------------------------------------------

        constexpr std::array kVolumeOptions{
            Option{
                .label = localization::Same("Radio", "Радіо", "Радио", "Rádio", "Radyo"),
                .description = {
                    "Volume of the radio.",
                    "Volume de la radio.",
                    "Lautstärke des Radios.",
                    "Volume della radio.",
                    "Volumen de la radio.",
                    "Гучність радіо.",
                    "Громкость радио.",
                    "Volume da rádio.",
                    "Radyo ses düzeyi.",
                },
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_nPrefsMusicVolume, 0.0f, kVolumeMax); },
                .set = [](int step) { SetRadioVolume(static_cast<char>(std::lround(FromStep(step, 0.0f, kVolumeMax)))); },
                .restore = [] { SetRadioVolume(kDefaultVolume); },
            },
            Option{
                .label = {"Sound Effects", "Effets sonores", "Soundeffekte", "Effetti sonori", "Efectos de sonido",
                          "Звукові ефекти", "Звуковые эффекты", "Efeitos sonoros", "Ses Efektleri"},
                .description = {
                    "Volume of everything else: sound effects and speech.",
                    "Volume de tout le reste\u00A0: effets sonores et voix.",
                    "Lautstärke von allem anderen: Soundeffekte und Sprache.",
                    "Volume di tutto il resto: effetti sonori e voci.",
                    "Volumen de todo lo demás: efectos de sonido y voces.",
                    "Гучність усього іншого: звукових ефектів і мови.",
                    "Громкость всего остального: звуковых эффектов и речи.",
                    "Volume de todo o resto: efeitos sonoros e falas.",
                    "Diğer her şeyin ses düzeyi: ses efektleri ve konuşmalar.",
                },
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_nPrefsSfxVolume, 0.0f, kVolumeMax); },
                .set = [](int step) { SetEffectsVolume(static_cast<char>(std::lround(FromStep(step, 0.0f, kVolumeMax)))); },
                .restore = [] { SetEffectsVolume(kDefaultVolume); },
            },
        };

        // The stations have the same names in every language. In the order of the game's numbers (eRadioID),
        // which start at 1: 0 is the emergency vehicles' radio, which can't be chosen.
        constexpr int kFirstStation = 1;
        constexpr std::array<Text, 13> kStations{{
            localization::Same("Playback FM"),
            localization::Same("K-Rose"),
            localization::Same("K-DST"),
            localization::Same("Bounce FM"),
            localization::Same("SF-UR"),
            localization::Same("Radio Los Santos"),
            localization::Same("Radio X"),
            localization::Same("CSR 103.9"),
            localization::Same("K-Jah West"),
            localization::Same("Master Sounds 98.3"),
            localization::Same("WCTR"),
            {"User Tracks", "Pistes perso", "Eigene Titel", "Brani personali", "Pistas propias", "Власна музика",
             "Своя музыка", "Suas músicas", "Kullanıcı Parçaları"},
            kOff,
        }};

        constexpr Text kUserTracksFolder{
            "Put your music in Documents\\GTA San Andreas User Files\\User Tracks.",
            "Placez votre musique dans Documents\\GTA San Andreas User Files\\User Tracks.",
            "Lege deine Musik in Dokumente\\GTA San Andreas User Files\\User Tracks.",
            "Metti la tua musica in Documenti\\GTA San Andreas User Files\\User Tracks.",
            "Pon tu música en Documentos\\GTA San Andreas User Files\\User Tracks.",
            "Покладіть свою музику в Documents\\GTA San Andreas User Files\\User Tracks.",
            "Положите свою музыку в Documents\\GTA San Andreas User Files\\User Tracks.",
            "Coloque suas músicas em Documents\\GTA San Andreas User Files\\User Tracks.",
            "Müziklerinizi Belgeler\\GTA San Andreas User Files\\User Tracks klasörüne koyun.",
        };

        constexpr std::array<Text, 3> kPlayModes{{
            localization::Same("Radio", "Радіо", "Радио", "Rádio", "Radyo"),
            {"Random", "Aléatoire", "Zufällig", "Casuale", "Aleatorio", "Випадково", "Случайно", "Aleatório",
             "Rastgele"},
            {"Sequential", "Dans l'ordre", "Der Reihe nach", "In sequenza", "En orden", "По черзі", "По порядку",
             "Em sequência", "Sıralı"},
        }};

        constexpr std::array kRadioOptions{
            Option{
                .label = {"Station", "Station", "Sender", "Stazione", "Emisora", "Станція", "Станция", "Estação",
                          "İstasyon"},
                .description = {
                    "The station playing here. In the game every vehicle has a station of its own, which you "
                    "change while driving.",
                    "La station diffusée ici. Dans le jeu, chaque véhicule a sa propre station, que vous changez "
                    "en conduisant.",
                    "Der Sender, der hier läuft. Im Spiel hat jedes Fahrzeug seinen eigenen Sender, den du beim "
                    "Fahren wechselst.",
                    "La stazione in onda qui. Nel gioco ogni veicolo ha la propria stazione, che cambi mentre "
                    "guidi.",
                    "La emisora que suena aquí. En el juego cada vehículo tiene su propia emisora, que cambias "
                    "al conducir.",
                    "Станція, що грає тут. У грі кожна машина має власну станцію, яку ви перемикаєте за кермом.",
                    "Станция, которая играет здесь. В игре у каждой машины своя станция, которую вы переключаете за рулём.",
                    "A estação que toca aqui. No jogo, cada veículo tem a sua própria estação, que você muda "
                    "enquanto dirige.",
                    "Burada çalan istasyon. Oyunda her aracın kendi istasyonu vardır ve sürerken değiştirebilirsiniz.",
                },
                .kind = Kind::Choice,
                .choices = kStations,
                // The radio preview notices the change and tunes to the new station.
                .get = [] {
                    return std::clamp(FrontEndMenuManager.m_nPrefsRadioStation - kFirstStation, 0,
                                      static_cast<int>(kStations.size()) - 1);
                },
                .set = [](int value) {
                    FrontEndMenuManager.m_nPrefsRadioStation = static_cast<char>(value + kFirstStation);
                },
                // The game has no default station: Restore keeps it.
            },
            Option{
                .label = {"Radio EQ", "Égaliseur radio", "Radio-EQ", "Equalizzatore radio", "Ecualizador de radio",
                          "Еквалайзер радіо", "Эквалайзер радио", "Equalizador da rádio", "Radyo Ekolayzırı"},
                .description = {
                    "Boosts the bass of the radio.",
                    "Renforce les basses de la radio.",
                    "Verstärkt die Bässe des Radios.",
                    "Potenzia i bassi della radio.",
                    "Refuerza los graves de la radio.",
                    "Підсилює баси радіо.",
                    "Усиливает басы радио.",
                    "Reforça os graves da rádio.",
                    "Radyonun bas seslerini güçlendirir.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsRadioEq); },
                .set = [](int value) {
                    FrontEndMenuManager.m_bPrefsRadioEq = value != 0;
                    AudioEngine.SetBassEnhanceOnOff(value != 0);
                },
                .restore = [] {
                    FrontEndMenuManager.m_bPrefsRadioEq = true;
                    AudioEngine.SetBassEnhanceOnOff(true);
                },
            },
            Option{
                .label = {"Radio Auto-Tune", "Réglage auto de la radio", "Automatische Senderwahl",
                          "Sintonia automatica", "Sintonía automática", "Автоналаштування радіо",
                          "Автонастройка радио", "Sintonia automática", "Otomatik Radyo Ayarı"},
                .description = {
                    "When you switch vehicles quickly, the new one keeps playing the station you were listening to.",
                    "Quand vous changez vite de véhicule, le nouveau garde la station que vous écoutiez.",
                    "Beim schnellen Wechsel des Fahrzeugs spielt das neue den Sender weiter, den du gehört hast.",
                    "Se cambi veicolo in fretta, quello nuovo mantiene la stazione che stavi ascoltando.",
                    "Si cambias rápido de vehículo, el nuevo mantiene la emisora que escuchabas.",
                    "Якщо швидко пересісти в іншу машину, там і далі гратиме станція, яку ви слухали.",
                    "Если быстро пересесть в другую машину, там продолжит играть станция, которую вы слушали.",
                    "Quando você troca de veículo rapidamente, o novo continua na estação que você estava ouvindo.",
                    "Hızlıca araç değiştirdiğinizde yeni araç dinlediğiniz istasyonu çalmaya devam eder.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsRadioAutoSelect); },
                .set = [](int value) {
                    FrontEndMenuManager.m_bPrefsRadioAutoSelect = value != 0;
                    AudioEngine.SetRadioAutoRetuneOnOff(value != 0);
                },
                .restore = [] {
                    FrontEndMenuManager.m_bPrefsRadioAutoSelect = true;
                    AudioEngine.SetRadioAutoRetuneOnOff(true);
                },
            },
        };

        constexpr std::array kUserTrackOptions{
            Option{
                .label = {"Play Mode", "Mode de lecture", "Wiedergabe", "Riproduzione", "Reproducción",
                          "Режим відтворення", "Режим воспроизведения", "Modo de reprodução", "Çalma Modu"},
                .description = {
                    "How your own music plays: in random order with adverts like a radio station, in random "
                    "order, or one after another.",
                    "Comment votre musique est lue : dans le désordre avec des publicités comme à la radio, "
                    "dans le désordre, ou dans l'ordre.",
                    "Wie deine eigene Musik läuft: zufällig mit Werbung wie im Radio, zufällig oder der Reihe nach.",
                    "Come viene riprodotta la tua musica: in ordine casuale con la pubblicità come alla radio, in "
                    "ordine casuale o in sequenza.",
                    "Cómo suena tu música: en orden aleatorio con anuncios como en la radio, en orden aleatorio o "
                    "una tras otra.",
                    "Як грає ваша музика: випадково й з рекламою, як на радіо, просто випадково або по черзі.",
                    "Как играет ваша музыка: случайно и с рекламой, как на радио, просто случайно или по порядку.",
                    "Como suas músicas tocam: em ordem aleatória com anúncios, como uma rádio, em ordem aleatória ou "
                    "uma após a outra.",
                    "Kendi müziklerinizin nasıl çalacağı: radyo gibi reklamlarla karışık, yalnızca karışık veya "
                    "sırayla.",
                },
                .kind = Kind::Choice,
                .choices = kPlayModes,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_nPrefsRadioMode); },
                .set = [](int value) { FrontEndMenuManager.m_nPrefsRadioMode = static_cast<char>(value); },
                .restore = [] { FrontEndMenuManager.m_nPrefsRadioMode = 0; },
                .note = kUserTracksFolder,
            },
            Option{
                .label = {"Automatic Scan", "Recherche auto", "Automatische Suche", "Ricerca automatica",
                          "Búsqueda automática", "Автоматичний пошук", "Автоматический поиск", "Busca automática",
                          "Otomatik Tarama"},
                .description = {
                    "Looks for new music every time the game starts.",
                    "Recherche de la nouvelle musique à chaque démarrage du jeu.",
                    "Sucht bei jedem Start des Spiels nach neuer Musik.",
                    "Cerca nuova musica a ogni avvio del gioco.",
                    "Busca música nueva cada vez que se inicia el juego.",
                    "Шукати нову музику під час кожного запуску гри.",
                    "Искать новую музыку при каждом запуске игры.",
                    "Procura músicas novas sempre que o jogo começa.",
                    "Oyun her açıldığında yeni müzikleri tarar.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsTracksAutoScan); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsTracksAutoScan = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsTracksAutoScan = false; },
                .note = kUserTracksFolder,
            },
        };

        constexpr std::array kAudioSections{
            Section{{"VOLUME", "VOLUME", "LAUTSTÄRKE", "VOLUME", "VOLUMEN", "ГУЧНІСТЬ", "ГРОМКОСТЬ",
                     "VOLUME", "SES DÜZEYİ"}, kVolumeOptions},
            Section{localization::Same("RADIO", "РАДІО", "РАДИО", "RÁDIO", "RADYO"), kRadioOptions},
            Section{{"USER TRACKS", "PISTES PERSO", "EIGENE TITEL", "BRANI PERSONALI", "PISTAS PROPIAS",
                     "ВЛАСНА МУЗИКА", "СВОЯ МУЗЫКА", "SUAS MÚSICAS", "KULLANICI PARÇALARI"},
                    kUserTrackOptions},
        };

        // --- Language ---------------------------------------------------------------------------

        constexpr std::array kLanguageOptions{
            Option{
                .label = {"Game Language", "Langue du jeu", "Sprache des Spiels", "Lingua del gioco",
                          "Idioma del juego", "Мова гри", "Язык игры", "Idioma do jogo", "Oyun Dili"},
                .description = {
                    "Language of the game's own texts and subtitles.",
                    "Langue des textes et des sous-titres du jeu.",
                    "Sprache der Texte und Untertitel des Spiels.",
                    "Lingua dei testi e dei sottotitoli del gioco.",
                    "Idioma de los textos y subtítulos del juego.",
                    "Мова текстів і субтитрів самої гри.",
                    "Язык текстов и субтитров самой игры.",
                    "Idioma dos textos e legendas do próprio jogo.",
                    "Oyunun kendi metinlerinin ve altyazılarının dili.",
                },
                .kind = Kind::Choice,
                .choices = kLanguages,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_nPrefsLanguage); },
                .set = [](int value) {
                    // What the stock Language page does: reload the texts in the new language.
                    FrontEndMenuManager.m_nPrefsLanguage = static_cast<char>(value);
                    FrontEndMenuManager.m_bReinitLanguageSettings = true;
                    FrontEndMenuManager.InitialiseChangedLanguageSettings(false);
                },
                // The game has no default language to go back to: Restore keeps it.
            },
            Option{
                .label = {"Menu Language", "Langue des menus", "Sprache der Menüs", "Lingua dei menu",
                          "Idioma de los menús", "Мова меню", "Язык меню", "Idioma do menu", "Menü Dili"},
                .description = {
                    "Language of these menus and of the map. The game itself has no Ukrainian, Russian, Portuguese or "
                    "Turkish, so its subtitles stay in the language above.",
                    "Langue de ces menus et de la carte. Le jeu n'existe ni en ukrainien, ni en russe, ni en portugais, "
                    "ni en turc\u00A0: ses sous-titres restent dans la langue ci-dessus.",
                    "Sprache dieser Menüs und der Karte. Das Spiel selbst gibt es nicht auf Ukrainisch, Russisch, "
                    "Portugiesisch oder Türkisch, seine Untertitel bleiben in der Sprache darüber.",
                    "Lingua di questi menu e della mappa. Il gioco non esiste in ucraino, russo, portoghese o turco, "
                    "quindi i suoi sottotitoli restano nella lingua qui sopra.",
                    "Idioma de estos menús y del mapa. El juego no está en ucraniano, ruso, portugués ni turco, así que "
                    "sus subtítulos siguen en el idioma de arriba.",
                    "Мова цих меню й карти. У самій грі немає української, російської, португальської та турецької, "
                    "тому субтитри лишаються мовою, вибраною вище.",
                    "Язык этих меню и карты. В самой игре нет украинского, русского, португальского и турецкого, "
                    "поэтому субтитры остаются на языке, выбранном выше.",
                    "Idioma destes menus e do mapa. O jogo em si não tem ucraniano, russo, português nem turco, então "
                    "as legendas continuam no idioma acima.",
                    "Bu menülerin ve haritanın dili. Oyunun kendisinde Türkçe olmadığı için altyazılar yukarıdaki oyun "
                    "dilinde kalır.",
                },
                .kind = Kind::Choice,
                .choices = kMenuLanguages,
                .get = [] { return static_cast<int>(mod_settings::MenuLanguage()); },
                .set = [](int value) { mod_settings::SetMenuLanguage(static_cast<mod_settings::Menus>(value)); },
                // Restore keeps this one too: nobody wants to look for it in another language.
            },
        };

        constexpr std::array kLanguageSections{
            Section{{"LANGUAGE", "LANGUE", "SPRACHE", "LINGUA", "IDIOMA", "МОВА", "ЯЗЫК", "IDIOMA",
                     "DİL"}, kLanguageOptions},
        };

        constexpr std::array kTabs{
            Tab{.title = {"CONTROLS", "COMMANDES", "STEUERUNG", "COMANDI", "CONTROLES", "КЕРУВАННЯ", "УПРАВЛЕНИЕ",
                          "CONTROLES", "KONTROLLER"},
                .sections = kControlsSections,
                .page = Page::Keys},
            Tab{{"MOUSE", "SOURIS", "MAUS", "MOUSE", "RATÓN", "МИША", "МЫШЬ", "MOUSE", "FARE"}, kMouseSections},
            Tab{{"GAME", "JEU", "SPIEL", "GIOCO", "JUEGO", "ГРА", "ИГРА", "JOGO", "OYUN"}, kGameSections},
            Tab{{"GRAPHICS", "GRAPHISMES", "GRAFIK", "GRAFICA", "GRÁFICOS", "ГРАФІКА", "ГРАФИКА",
                 "GRÁFICOS", "GRAFİKLER"}, kGraphicsSections},
            Tab{.title = localization::Same("AUDIO", "ЗВУК", "ЗВУК", "ÁUDIO", "SES"),
                .sections = kAudioSections,
                .playsRadio = true},
            Tab{{"LANGUAGE", "LANGUE", "SPRACHE", "LINGUA", "IDIOMA", "МОВА", "ЯЗЫК", "IDIOMA",
                 "DİL"}, kLanguageSections},
            Tab{.title = {"MODS", "MODS", "MODS", "MOD", "MODS", "МОДИ", "МОДЫ", "MODS", "MODLAR"}, .page = Page::Mods},
        };

        // --- Saving -----------------------------------------------------------------------------

        struct SaveState
        {
            bool changed = false;
            Clock::time_point lastChange;
        };

        SaveState& Saving()
        {
            static SaveState state;
            return state;
        }

        void Save()
        {
            Saving().changed = false;
            FrontEndMenuManager.SaveSettings();
            log::Info("Settings saved");
        }
    }

    std::span<const Tab> Tabs()
    {
        const std::span<const Tab> tabs = kTabs;
        return mods_tab::IsAvailable() ? tabs : tabs.first(tabs.size() - 1);
    }

    void MarkChanged()
    {
        Saving().changed = true;
        Saving().lastChange = Clock::now();
    }

    bool IsAvailable(const Option& option)
    {
        return !option.available || option.available();
    }

    int ValueCount(const Option& option)
    {
        switch (option.kind)
        {
        case Kind::Toggle:
            return 2;
        case Kind::Choice:
            return option.count ? option.count() : static_cast<int>(option.choices.size());
        case Kind::Slider:
            return kSliderSteps + 1;
        case Kind::Link:
            return 0;
        }
        return 0;
    }

    std::string ChoiceName(const Option& option, int value)
    {
        if (value < 0 || value >= ValueCount(option))
        {
            return "?";
        }
        return option.choiceName ? option.choiceName(value) : std::string(localization::Tr(option.choices[value]));
    }

    std::string ValueName(const Option& option, int value)
    {
        static constexpr Text kOnValue{"On", "Activé", "An", "Attivo", "Sí", "Увімк.", "Вкл.", "Ativado", "Açık"};
        static constexpr Text kOffValue{"Off", "Désactivé", "Aus", "Disattivo", "No", "Вимк.", "Выкл.", "Desativado",
                                        "Kapalı"};
        if (option.kind == Kind::Choice)
        {
            return ChoiceName(option, value);
        }
        return std::string(localization::Tr(value != 0 ? kOnValue : kOffValue));
    }

    void Change(const Option& option, int value)
    {
        if (!IsAvailable(option) || !option.set || !option.get)
        {
            return;
        }
        if (option.kind == Kind::Slider)
        {
            value = std::clamp(value, 0, kSliderSteps);
        }
        else
        {
            const int count = ValueCount(option);
            if (count <= 0)
            {
                return;
            }
            value = ((value % count) + count) % count;
        }
        if (value == option.get())
        {
            return;
        }
        option.set(value);
        if (option.apply)
        {
            return; // only picked so far; Apply() puts it to use and saves it
        }
        MarkChanged();
        log::Info("Settings: {} = {}", option.label.english, value);
    }

    bool IsPending(const Option& option)
    {
        return option.pending && option.pending();
    }

    void Apply(const Option& option)
    {
        if (option.apply && IsAvailable(option) && IsPending(option))
        {
            option.apply();
            MarkChanged();
        }
    }

    void Cancel(const Option& option)
    {
        if (option.cancel && IsPending(option))
        {
            option.cancel();
        }
    }

    void Restore(const Tab& tab)
    {
        for (const Section& section : tab.sections)
        {
            for (const Option& option : section.options)
            {
                if (option.restore)
                {
                    option.restore();
                }
            }
        }
        MarkChanged();
        log::Info("Settings: {} restored to defaults", tab.title.english);
    }

    void RestoreAll()
    {
        for (const Tab& tab : kTabs)
        {
            if (!tab.sections.empty()) // the mods aren't settings of the game
            {
                Restore(tab);
            }
        }
    }

    void SaveWhenIdle()
    {
        if (Saving().changed && Clock::now() - Saving().lastChange >= kSaveDelay)
        {
            Save();
        }
    }

    void SaveIfChanged()
    {
        if (Saving().changed)
        {
            Save();
        }
    }
}
