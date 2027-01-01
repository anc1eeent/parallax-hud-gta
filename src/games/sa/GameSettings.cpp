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

        constexpr Text kOff{"Off", "Désactivé", "Aus", "Disattivo", "Desactivado", "Вимк.", "Выкл.", "Desativado"};
        constexpr std::array<Text, 3> kRadarModes{{
            {"Map & Blips", "Carte et icônes", "Karte und Symbole", "Mappa e icone", "Mapa e iconos",
             "Карта й позначки", "Карта и метки", "Mapa e ícones"},
            {"Blips Only", "Icônes seules", "Nur Symbole", "Solo icone", "Solo iconos", "Лише позначки",
             "Только метки", "Só ícones"},
            kOff,
        }};
        constexpr std::array<Text, 4> kFxQualities{{
            {"Low", "Faible", "Niedrig", "Bassa", "Baja", "Низькі", "Низкие", "Baixa"},
            {"Medium", "Moyenne", "Mittel", "Media", "Media", "Середні", "Средние", "Média"},
            {"High", "Élevée", "Hoch", "Alta", "Alta", "Високі", "Высокие", "Alta"},
            {"Very High", "Très élevée", "Sehr hoch", "Molto alta", "Muy alta", "Дуже високі", "Очень высокие",
             "Muito alta"},
        }};

        // In the order of mod_settings::Buttons.
        constexpr std::array<Text, 3> kButtonIcons{
            Text{"Automatic", "Automatique", "Automatisch", "Automatico", "Automático", "Автоматично", "Автоматически",
                 "Automático"},
            localization::Same("Xbox"),
            localization::Same("PlayStation"),
        };

        constexpr Text kNeedsMouseAndKeyboard{
            "Not available while Gamepad is on, on the Controls tab.",
            "Indisponible quand Manette est activé dans l'onglet Commandes.",
            "Nicht verfügbar, solange Gamepad im Tab Steuerung an ist.",
            "Non disponibile se Controller è attivo nella scheda Comandi.",
            "No disponible si Mando está activado en la pestaña Controles.",
            "Недоступно, поки на вкладці «Керування» увімкнено геймпад.",
            "Недоступно, пока на вкладке «Управление» включён геймпад.",
            "Indisponível enquanto Controle estiver ativado na aba Controles.",
        };

        // --- Controls ---------------------------------------------------------------------------

        constexpr std::array kControlsOptions{
            Option{
                .label = {"Control Scheme", "Mode de contrôle", "Steuerung", "Schema di controllo",
                          "Esquema de control", "Схема керування", "Схема управления", "Esquema de controle"},
                .kind = Kind::Choice,
                .get = key_bindings::CurrentScheme,
                .set = key_bindings::ApplyScheme,
                .restore = [] { key_bindings::ApplyScheme(0); },
                .count = key_bindings::SchemeCount,
                .choiceName = key_bindings::SchemeName,
            },
            // With a gamepad the camera no longer follows the mouse; the keys keep working.
            Option{
                .label = {"Gamepad", "Manette", "Gamepad", "Controller", "Mando", "Геймпад", "Геймпад", "Controle"},
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_nController); },
                .set = [](int value) { SetGamepad(value != 0); },
                .restore = [] { SetGamepad(false); },
            },
            Option{
                .label = {"Button Icons", "Icônes des boutons", "Tastensymbole", "Icone dei pulsanti", "Iconos de botones",
                          "Значки кнопок", "Значки кнопок", "Ícones dos botões"},
                .kind = Kind::Choice,
                .choices = kButtonIcons,
                .get = [] { return static_cast<int>(mod_settings::ButtonIcons()); },
                .set = [](int value) { mod_settings::SetButtonIcons(static_cast<mod_settings::Buttons>(value)); },
                .restore = [] { mod_settings::SetButtonIcons(mod_settings::Buttons::Automatic); },
            },
        };

        constexpr std::array kControlsSections{
            Section{{"CONTROLS", "COMMANDES", "STEUERUNG", "COMANDI", "CONTROLES", "КЕРУВАННЯ",
                     "УПРАВЛЕНИЕ", "CONTROLES"}, kControlsOptions},
        };

        // --- Mouse ------------------------------------------------------------------------------

        constexpr std::array kMouseLookOptions{
            Option{
                .label = {"Sensitivity", "Sensibilité", "Empfindlichkeit", "Sensibilità", "Sensibilidad",
                          "Чутливість", "Чувствительность", "Sensibilidade"},
                .description = {
                    "How fast the camera turns when you move the mouse.",
                    "Vitesse de rotation de la caméra quand vous bougez la souris.",
                    "Wie schnell sich die Kamera dreht, wenn du die Maus bewegst.",
                    "Quanto velocemente ruota la visuale quando muovi il mouse.",
                    "Lo rápido que gira la cámara al mover el ratón.",
                    "Як швидко обертається камера, коли ви рухаєте мишею.",
                    "Как быстро поворачивается камера, когда вы двигаете мышью.",
                    "A velocidade com que a câmera gira quando você move o mouse.",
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
                          "Инверсия по вертикали", "Inverter eixo vertical"},
                .description = {
                    "Moving the mouse forward looks down instead of up.",
                    "Pousser la souris vers l'avant fait regarder vers le bas au lieu du haut.",
                    "Die Maus nach vorn zu bewegen, lässt dich nach unten statt nach oben schauen.",
                    "Spingendo il mouse in avanti guardi in basso invece che in alto.",
                    "Al mover el ratón hacia delante, la cámara mira hacia abajo en vez de hacia arriba.",
                    "Рух миші вперед опускає погляд, а не піднімає.",
                    "Движение мыши вперёд опускает взгляд, а не поднимает.",
                    "Mover o mouse para a frente faz olhar para baixo em vez de para cima.",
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
                          "Conducir con el ratón", "Кермувати мишею", "Руление мышью", "Dirigir com o mouse"},
                .description = {
                    "Steer cars and bikes with the mouse instead of the keys.",
                    "Dirigez les voitures et les motos avec la souris plutôt qu'avec les touches.",
                    "Lenke Autos und Motorräder mit der Maus statt mit den Tasten.",
                    "Guida auto e moto con il mouse invece che con i tasti.",
                    "Dirige coches y motos con el ratón en lugar de las teclas.",
                    "Кермувати автомобілями й мотоциклами мишею, а не клавішами.",
                    "Управлять машинами и мотоциклами мышью, а не клавишами.",
                    "Dirija carros e motos com o mouse em vez das teclas.",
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
                          "Volar con el ratón", "Літати мишею", "Полёт с мышью", "Voar com o mouse"},
                .description = {
                    "Fly planes and helicopters with the mouse.",
                    "Pilotez les avions et les hélicoptères avec la souris.",
                    "Steuere Flugzeuge und Hubschrauber mit der Maus.",
                    "Pilota aerei ed elicotteri con il mouse.",
                    "Pilota aviones y helicópteros con el ratón.",
                    "Керувати літаками й вертольотами мишею.",
                    "Управлять самолётами и вертолётами мышью.",
                    "Pilote aviões e helicópteros com o mouse.",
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
            Section{{"LOOK", "VUE", "KAMERA", "VISUALE", "CÁMARA", "КАМЕРА", "КАМЕРА", "CÂMERA"}, kMouseLookOptions},
            Section{{"VEHICLES", "VÉHICULES", "FAHRZEUGE", "VEICOLI", "VEHÍCULOS", "ТРАНСПОРТ",
                     "ТРАНСПОРТ", "VEÍCULOS"}, kMouseVehicleOptions},
        };

        // --- Display ----------------------------------------------------------------------------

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
        };

        constexpr std::array kScreenOptions{
            Option{
                .label = {"Resolution", "Résolution", "Auflösung", "Risoluzione", "Resolución",
                          "Роздільна здатність", "Разрешение", "Resolução"},
                .description = {
                    "The size of the picture in pixels. Your screen's own resolution looks sharpest.",
                    "La taille de l'image en pixels. La résolution native de l'écran est la plus nette.",
                    "Die Größe des Bildes in Pixeln. Am schärfsten ist die eigene Auflösung des Bildschirms.",
                    "La dimensione dell'immagine in pixel. La risoluzione nativa dello schermo è la più nitida.",
                    "El tamaño de la imagen en píxeles. La resolución nativa de la pantalla es la más nítida.",
                    "Розмір зображення в пікселях. Найчіткіша та, що збігається з роздільною здатністю екрана.",
                    "Размер изображения в пикселях. Чётче всего то, что совпадает с разрешением экрана.",
                    "O tamanho da imagem em pixels. A resolução da sua própria tela fica mais nítida.",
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
                },
                .count = video_settings::ResolutionCount,
                .choiceName = video_settings::ResolutionLabel,
                .pending = video_settings::IsResolutionPending,
                .apply = video_settings::ApplyResolution,
                .cancel = video_settings::CancelResolution,
            },
            Option{
                .label = {"Brightness", "Luminosité", "Helligkeit", "Luminosità", "Brillo", "Яскравість", "Яркость",
                          "Brilho"},
                .description = {
                    "How bright the picture is. 5 is the game's normal look.",
                    "La luminosité de l'image. 5 est l'aspect normal du jeu.",
                    "Wie hell das Bild ist. 5 ist das normale Aussehen des Spiels.",
                    "Quanto è luminosa l'immagine. 5 è l'aspetto normale del gioco.",
                    "Lo luminosa que es la imagen. 5 es el aspecto normal del juego.",
                    "Наскільки яскраве зображення. 5 – звичайний вигляд гри.",
                    "Насколько яркое изображение. 5 – обычный вид игры.",
                    "O brilho da imagem. 5 é o visual normal do jogo.",
                },
                .kind = Kind::Slider,
                .get = BrightnessStep,
                .set = SetBrightnessStep,
                .restore = [] { FrontEndMenuManager.m_nPrefsBrightness = brightness::kNormal; },
            },
            Option{
                .label = {"Widescreen", "Écran large", "Breitbild", "Widescreen", "Panorámico", "Широкий екран",
                          "Широкий экран", "Tela larga"},
                .description = {
                    "The game's own widescreen mode.",
                    "Le mode écran large du jeu.",
                    "Der Breitbildmodus des Spiels.",
                    "La modalità widescreen del gioco.",
                    "El modo panorámico del propio juego.",
                    "Власний широкоекранний режим гри.",
                    "Собственный широкоэкранный режим игры.",
                    "O modo de tela larga do próprio jogo.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsUseWideScreen); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsUseWideScreen = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsUseWideScreen = false; },
            },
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
                },
                .kind = Kind::Choice,
                .choices = kRadarModes,
                .get = [] { return FrontEndMenuManager.m_nPrefsRadarMode; },
                .set = [](int value) { FrontEndMenuManager.m_nPrefsRadarMode = value; },
                .restore = [] { FrontEndMenuManager.m_nPrefsRadarMode = 0; },
            },
            Option{
                .label = {"Subtitles", "Sous-titres", "Untertitel", "Sottotitoli", "Subtítulos", "Субтитри",
                          "Субтитры", "Legendas"},
                .description = {
                    "Show what characters say as text.",
                    "Affiche les dialogues des personnages sous forme de texte.",
                    "Zeigt, was die Figuren sagen, als Text.",
                    "Mostra come testo ciò che dicono i personaggi.",
                    "Muestra como texto lo que dicen los personajes.",
                    "Показувати текстом те, що кажуть персонажі.",
                    "Показывать текстом то, что говорят персонажи.",
                    "Mostra em texto o que os personagens dizem.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowSubtitles); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowSubtitles = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowSubtitles = false; },
            },
            Option{
                .label = {"Map Legend", "Légende de la carte", "Kartenlegende", "Legenda della mappa",
                          "Leyenda del mapa", "Легенда карти", "Легенда карты", "Legenda do mapa"},
                .description = {
                    "Show the list of map icons next to the map in the pause menu.",
                    "Affiche la liste des icônes à côté de la carte du menu pause.",
                    "Zeigt die Liste der Kartensymbole neben der Karte im Pausenmenü.",
                    "Mostra l'elenco delle icone accanto alla mappa nel menu di pausa.",
                    "Muestra la lista de iconos junto al mapa del menú de pausa.",
                    "Показувати список значків поруч із картою в меню паузи.",
                    "Показывать список значков рядом с картой в меню паузы.",
                    "Mostra a lista de ícones ao lado do mapa no menu de pausa.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsShowLegends); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsShowLegends = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsShowLegends = false; },
            },
            Option{
                .label = {"Map Fog", "Brouillard de la carte", "Nebel auf der Karte", "Nebbia sulla mappa",
                          "Niebla en el mapa", "Туман на карті", "Туман на карте", "Névoa do mapa"},
                .description = {
                    "Fog hides the places where you have never been. Turn it off to see the whole map.",
                    "Le brouillard cache les lieux où vous n'êtes jamais allé. Désactivez-le pour voir toute la carte.",
                    "Nebel verbirgt die Orte, an denen du noch nie warst. Schalte ihn aus, um die ganze Karte zu sehen.",
                    "La nebbia nasconde i luoghi dove non sei mai stato. Disattivala per vedere tutta la mappa.",
                    "La niebla oculta los lugares en los que nunca has estado. Desactívala para ver todo el mapa.",
                    "Туман ховає місця, де ви ще не були. Вимкніть його, щоб бачити всю карту.",
                    "Туман скрывает места, где вы ещё не были. Выключите его, чтобы видеть всю карту.",
                    "A névoa esconde os lugares onde você nunca esteve. Desative para ver o mapa inteiro.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(mod_settings::MapFog()); },
                .set = [](int value) { mod_settings::SetMapFog(value != 0); },
                .restore = [] { mod_settings::SetMapFog(true); },
            },
        };

        constexpr std::array kGalleryOptions{
            Option{
                .label = {"Store Gallery Photos", "Enregistrer les photos", "Fotos speichern",
                          "Salva foto nella galleria", "Guardar fotos en la galería", "Зберігати фото в галерею",
                          "Сохранять фото в галерею", "Guardar fotos da galeria"},
                .description = {
                    "Keep the pictures taken with the in-game camera in the Gallery folder.",
                    "Conserve les photos prises avec l'appareil du jeu dans le dossier Gallery.",
                    "Speichert die Bilder der Kamera im Spiel im Ordner Gallery.",
                    "Conserva le foto scattate con la fotocamera del gioco nella cartella Gallery.",
                    "Guarda las fotos hechas con la cámara del juego en la carpeta Gallery.",
                    "Зберігати знімки, зроблені камерою в грі, у папці Gallery.",
                    "Сохранять снимки, сделанные камерой в игре, в папке Gallery.",
                    "Guarda na pasta Gallery as fotos tiradas com a câmera do jogo.",
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsSavePhotos); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsSavePhotos = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsSavePhotos = true; },
            },
        };

        constexpr std::array kDisplaySections{
            Section{{"SCREEN", "ÉCRAN", "BILDSCHIRM", "SCHERMO", "PANTALLA", "ЕКРАН", "ЭКРАН", "TELA"}, kScreenOptions},
            Section{{"INTERFACE", "INTERFACE", "OBERFLÄCHE", "INTERFACCIA", "INTERFAZ", "ІНТЕРФЕЙС",
                     "ИНТЕРФЕЙС", "INTERFACE"}, kHudOptions},
            Section{{"GALLERY", "GALERIE", "GALERIE", "GALLERIA", "GALERÍA", "ГАЛЕРЕЯ", "ГАЛЕРЕЯ",
                     "GALERIA"}, kGalleryOptions},
        };

        // --- Graphics ---------------------------------------------------------------------------

        constexpr std::array kQualityOptions{
            Option{
                .label = {"Draw Distance", "Distance d'affichage", "Sichtweite", "Distanza visiva",
                          "Distancia de dibujado", "Дальність промальовування", "Дальность прорисовки",
                          "Distância de visão"},
                .description = {
                    "How far away buildings and objects stay detailed.",
                    "Jusqu'à quelle distance les bâtiments et les objets restent détaillés.",
                    "Wie weit entfernt Gebäude und Objekte detailliert bleiben.",
                    "Fino a che distanza edifici e oggetti restano dettagliati.",
                    "Hasta qué distancia los edificios y objetos mantienen el detalle.",
                    "На якій відстані будівлі й об'єкти лишаються деталізованими.",
                    "На каком расстоянии здания и объекты остаются детальными.",
                    "Até que distância os prédios e objetos mantêm os detalhes.",
                },
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_fPrefsLOD, kDrawDistanceMin, kDrawDistanceMax); },
                .set = [](int step) { SetDrawDistance(FromStep(step, kDrawDistanceMin, kDrawDistanceMax)); },
                .restore = [] { SetDrawDistance(kDefaultDrawDistance); },
            },
            Option{
                .label = {"Visual Effects", "Effets visuels", "Visuelle Effekte", "Effetti visivi",
                          "Efectos visuales", "Візуальні ефекти", "Визуальные эффекты", "Efeitos visuais"},
                .description = {
                    "Detail of effects such as smoke, fire, sparks and water.",
                    "Détail des effets comme la fumée, le feu, les étincelles et l'eau.",
                    "Detailgrad von Effekten wie Rauch, Feuer, Funken und Wasser.",
                    "Dettaglio di effetti come fumo, fuoco, scintille e acqua.",
                    "Detalle de efectos como el humo, el fuego, las chispas y el agua.",
                    "Деталізація ефектів: диму, вогню, іскор і води.",
                    "Детализация эффектов: дыма, огня, искр и воды.",
                    "O detalhe de efeitos como fumaça, fogo, faíscas e água.",
                },
                .kind = Kind::Choice,
                .choices = kFxQualities,
                .get = [] { return static_cast<int>(g_fx.GetFxQuality()); },
                .set = [](int value) { g_fx.SetFxQuality(static_cast<FxQuality_e>(value)); },
                .restore = [] { g_fx.SetFxQuality(FXQUALITY_HIGH); },
            },
            Option{
                .label = {"Anti-Aliasing", "Anticrénelage", "Kantenglättung", "Anti-aliasing", "Antialiasing",
                          "Згладжування", "Сглаживание", "Anti-aliasing"},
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
                          "MIP-текстурування", "MIP-текстурирование", "Mip mapping"},
                .description = {
                    "Smooths textures in the distance.",
                    "Adoucit les textures au loin.",
                    "Glättet Texturen in der Ferne.",
                    "Ammorbidisce le texture in lontananza.",
                    "Suaviza las texturas a lo lejos.",
                    "Згладжує текстури вдалині.",
                    "Сглаживает текстуры вдали.",
                    "Suaviza as texturas ao longe.",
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
                },
            },
        };

        constexpr std::array kPerformanceOptions{
            Option{
                .label = {"Frame Limiter", "Limiteur d'images", "Bildratenbegrenzung", "Limitatore di fotogrammi",
                          "Limitador de fotogramas", "Обмеження кадрів", "Ограничение кадров", "Limitador de quadros"},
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
                },
                .kind = Kind::Toggle,
                .get = [] { return static_cast<int>(FrontEndMenuManager.m_bPrefsVsync); },
                .set = [](int value) { FrontEndMenuManager.m_bPrefsVsync = value != 0; },
                .restore = [] { FrontEndMenuManager.m_bPrefsVsync = true; },
            },
        };

        constexpr std::array kGraphicsSections{
            Section{{"QUALITY", "QUALITÉ", "QUALITÄT", "QUALITÀ", "CALIDAD", "ЯКІСТЬ", "КАЧЕСТВО",
                     "QUALIDADE"}, kQualityOptions},
            Section{{"PERFORMANCE", "PERFORMANCES", "LEISTUNG", "PRESTAZIONI", "RENDIMIENTO", "ШВИДКОДІЯ",
                     "БЫСТРОДЕЙСТВИЕ", "DESEMPENHO"}, kPerformanceOptions},
        };

        // --- Audio ------------------------------------------------------------------------------

        constexpr std::array kVolumeOptions{
            Option{
                .label = localization::Same("Radio", "Радіо", "Радио", "Rádio"),
                .description = {
                    "Volume of the radio.",
                    "Volume de la radio.",
                    "Lautstärke des Radios.",
                    "Volume della radio.",
                    "Volumen de la radio.",
                    "Гучність радіо.",
                    "Громкость радио.",
                    "Volume da rádio.",
                },
                .kind = Kind::Slider,
                .get = [] { return ToStep(FrontEndMenuManager.m_nPrefsMusicVolume, 0.0f, kVolumeMax); },
                .set = [](int step) { SetRadioVolume(static_cast<char>(std::lround(FromStep(step, 0.0f, kVolumeMax)))); },
                .restore = [] { SetRadioVolume(kDefaultVolume); },
            },
            Option{
                .label = {"Sound Effects", "Effets sonores", "Soundeffekte", "Effetti sonori", "Efectos de sonido",
                          "Звукові ефекти", "Звуковые эффекты", "Efeitos sonoros"},
                .description = {
                    "Volume of everything else: sound effects and speech.",
                    "Volume de tout le reste\u00A0: effets sonores et voix.",
                    "Lautstärke von allem anderen: Soundeffekte und Sprache.",
                    "Volume di tutto il resto: effetti sonori e voci.",
                    "Volumen de todo lo demás: efectos de sonido y voces.",
                    "Гучність усього іншого: звукових ефектів і мови.",
                    "Громкость всего остального: звуковых эффектов и речи.",
                    "Volume de todo o resto: efeitos sonoros e falas.",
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
            localization::Same("Non Stop Pop FM"),
            localization::Same("Master Sounds 98.3"),
            localization::Same("WCTR"),
            {"User Tracks", "Pistes perso", "Eigene Titel", "Brani personali", "Pistas propias", "Власна музика",
             "Своя музыка", "Suas músicas"},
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
        };

        constexpr std::array<Text, 3> kPlayModes{{
            localization::Same("Radio", "Радіо", "Радио", "Rádio"),
            {"Random", "Aléatoire", "Zufällig", "Casuale", "Aleatorio", "Випадково", "Случайно", "Aleatório"},
            {"Sequential", "Dans l'ordre", "Der Reihe nach", "In sequenza", "En orden", "По черзі", "По порядку",
             "Em sequência"},
        }};

        constexpr std::array kRadioOptions{
            Option{
                .label = {"Station", "Station", "Sender", "Stazione", "Emisora", "Станція", "Станция", "Estação"},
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
                          "Еквалайзер радіо", "Эквалайзер радио", "Equalizador da rádio"},
                .description = {
                    "Boosts the bass of the radio.",
                    "Renforce les basses de la radio.",
                    "Verstärkt die Bässe des Radios.",
                    "Potenzia i bassi della radio.",
                    "Refuerza los graves de la radio.",
                    "Підсилює баси радіо.",
                    "Усиливает басы радио.",
                    "Reforça os graves da rádio.",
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
                          "Автонастройка радио", "Sintonia automática"},
                .description = {
                    "When you switch vehicles quickly, the new one keeps playing the station you were listening to.",
                    "Quand vous changez vite de véhicule, le nouveau garde la station que vous écoutiez.",
                    "Beim schnellen Wechsel des Fahrzeugs spielt das neue den Sender weiter, den du gehört hast.",
                    "Se cambi veicolo in fretta, quello nuovo mantiene la stazione che stavi ascoltando.",
                    "Si cambias rápido de vehículo, el nuevo mantiene la emisora que escuchabas.",
                    "Якщо швидко пересісти в іншу машину, там і далі гратиме станція, яку ви слухали.",
                    "Если быстро пересесть в другую машину, там продолжит играть станция, которую вы слушали.",
                    "Quando você troca de veículo rapidamente, o novo continua na estação que você estava ouvindo.",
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
                          "Режим відтворення", "Режим воспроизведения", "Modo de reprodução"},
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
                          "Búsqueda automática", "Автоматичний пошук", "Автоматический поиск", "Busca automática"},
                .description = {
                    "Looks for new music every time the game starts.",
                    "Recherche de la nouvelle musique à chaque démarrage du jeu.",
                    "Sucht bei jedem Start des Spiels nach neuer Musik.",
                    "Cerca nuova musica a ogni avvio del gioco.",
                    "Busca música nueva cada vez que se inicia el juego.",
                    "Шукати нову музику під час кожного запуску гри.",
                    "Искать новую музыку при каждом запуске игры.",
                    "Procura músicas novas sempre que o jogo começa.",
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
                     "VOLUME"}, kVolumeOptions},
            Section{localization::Same("RADIO", "РАДІО", "РАДИО", "RÁDIO"), kRadioOptions},
            Section{{"USER TRACKS", "PISTES PERSO", "EIGENE TITEL", "BRANI PERSONALI", "PISTAS PROPIAS",
                     "ВЛАСНА МУЗИКА", "СВОЯ МУЗЫКА", "SUAS MÚSICAS"},
                    kUserTrackOptions},
        };

        constexpr std::array kTabs{
            Tab{.title = {"CONTROLS", "COMMANDES", "STEUERUNG", "COMANDI", "CONTROLES", "КЕРУВАННЯ", "УПРАВЛЕНИЕ",
                          "CONTROLES"},
                .sections = kControlsSections,
                .page = Page::Keys},
            Tab{{"MOUSE", "SOURIS", "MAUS", "MOUSE", "RATÓN", "МИША", "МЫШЬ", "MOUSE"}, kMouseSections},
            Tab{{"DISPLAY", "AFFICHAGE", "ANZEIGE", "SCHERMO", "PANTALLA", "ЕКРАН", "ЭКРАН", "TELA"}, kDisplaySections},
            Tab{{"GRAPHICS", "GRAPHISMES", "GRAFIK", "GRAFICA", "GRÁFICOS", "ГРАФІКА", "ГРАФИКА",
                 "GRÁFICOS"}, kGraphicsSections},
            Tab{.title = localization::Same("AUDIO", "ЗВУК", "ЗВУК", "ÁUDIO"), .sections = kAudioSections, .playsRadio = true},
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
        return tabs;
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
        static constexpr Text kOnValue{"On", "Activé", "An", "Attivo", "Sí", "Увімк.", "Вкл.", "Ativado"};
        static constexpr Text kOffValue{"Off", "Désactivé", "Aus", "Disattivo", "No", "Вимк.", "Выкл.", "Desativado"};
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
