#include "games/sa/ModsTab.h"

// For the VK_ codes. The min and max macros of <windows.h> would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>

#include "core/Input.h"
#include "core/ModLoaderSettings.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/InstalledMods.h"
#include "games/sa/Localization.h"
#include "games/sa/MenuKeys.h"

namespace parallax::sa::mods_tab
{
    namespace
    {
        using installed_mods::Lock;
        using installed_mods::Mod;
        using localization::Text;
        using localization::Tr;
        using render::Canvas;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using widgets::kInk;
        using widgets::kMargin;
        using gamepad::Button;
        using widgets::Prompt;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kNote = Color::FromHex(0xD9F2B5);
        constexpr std::uint8_t kDimmedAlpha = 130;
        constexpr std::uint8_t kDimmedOnWhiteAlpha = 165;

        // Layout in virtual units (1920x1080 reference). The list is as wide as on the other tabs, but its rows are lower:
        // there can be hundreds of mods.
        constexpr float kTop = 288.0f;
        constexpr float kListWidth = 1080.0f;
        constexpr float kHeadingHeight = 56.0f;
        constexpr float kRowHeight = 46.0f;
        constexpr float kRowPitch = 50.0f;
        constexpr float kRowPadding = 24.0f;
        constexpr float kSolidPart = 0.89f; // of the white bar behind the selected row; the values end inside it
        constexpr float kStateRight = kListWidth * kSolidPart - 16.0f;
        constexpr float kPriorityRight = kStateRight - 190.0f;
        constexpr float kNameRight = kPriorityRight - 90.0f;

        constexpr float kPanelLeft = kMargin + kListWidth + 120.0f;
        constexpr float kLineHeight = 42.0f;

        struct State
        {
            int row = 0;
            int top = 0; // the first row on the screen
            // What the settings say about the selected mod, found out again after every change: the answer to "can it be
            // turned on" takes a little work.
            Lock lock = Lock::None;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        const Mod* Selected()
        {
            const std::span<const Mod> mods = installed_mods::Mods();
            const std::size_t row = static_cast<std::size_t>(Current().row);
            return row < mods.size() ? &mods[row] : nullptr;
        }

        void Refresh()
        {
            const Mod* mod = Selected();
            Current().lock = mod ? installed_mods::LockOf(*mod) : Lock::None;
        }

        int VisibleRows(const Canvas& canvas)
        {
            const float bottom = canvas.Height() - kMargin - widgets::kKeyHeight - 48.0f;
            return std::max(1, static_cast<int>((bottom - kTop - kHeadingHeight - kRowHeight) / kRowPitch) + 1);
        }

        // The text, or its beginning and three dots if it is wider than this.
        std::string Shorten(const Painter& painter, std::string_view text, const TextStyle& style, float width)
        {
            if (painter.MeasureString(text, style) <= width)
            {
                return std::string(text);
            }
            std::string result;
            for (std::size_t end = text.size(); end > 0; --end)
            {
                // Only between two letters: in UTF-8 the later bytes of a letter begin with the bits 10.
                if (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
                {
                    continue;
                }
                result = std::string(text.substr(0, end)) + "...";
                if (painter.MeasureString(result, style) <= width)
                {
                    break;
                }
            }
            return result;
        }

        // --- The list -------------------------------------------------------------------------------------------

        void DrawHeading(Painter& painter, float opacity)
        {
            static constexpr Text kCount{"{} of {} on", "{} sur {} activés", "{} von {} an", "{} di {} attive",
                                         "{} de {} activados", "Увімкнено {} із {}", "Включено {} из {}",
                                         "{} de {} ativados", "{} / {} açık"};
            painter.DrawString({kMargin, kTop + 10.0f}, "MOD LOADER",
                               {fonts::Heading(), 40.0f, kWhite.Faded(opacity), 0.03f});
            const int on = installed_mods::CountOn();
            const std::size_t all = installed_mods::Mods().size();
            painter.DrawString({kMargin + kStateRight, kTop + 16.0f},
                               std::vformat(Tr(kCount), std::make_format_args(on, all)),
                               {fonts::Text(), 26.0f, kWhite.WithAlpha(200).Faded(opacity), 0.0f}, TextAlign::Right);
        }

        void DrawRow(Painter& painter, const Mod& mod, const Rect& row, bool selected, float opacity)
        {
            static constexpr Text kOn{"On", "Activé", "An", "Attivo", "Sí", "Увімк.", "Вкл.", "Ativado", "Açık"};
            static constexpr Text kOff{"Off", "Désactivé", "Aus", "Disattivo", "No", "Вимк.", "Выкл.", "Desativado",
                                       "Kapalı"};
            if (selected)
            {
                widgets::DrawHighlight(painter, row, kSolidPart, opacity);
            }
            else
            {
                widgets::DrawLine(painter, row.left, row.right, row.bottom + (kRowPitch - kRowHeight) * 0.5f, opacity);
            }

            // The mods that are off step back.
            const bool isOn = installed_mods::IsOn(mod);
            Color ink = selected ? kInk : kWhite;
            ink = (isOn ? ink : ink.WithAlpha(selected ? kDimmedOnWhiteAlpha : kDimmedAlpha)).Faded(opacity);
            const TextStyle style{fonts::TextMedium(), 28.0f, ink, 0.0f};
            const auto rightAt = [&](float right) { return Rect{row.left, row.top, row.left + right, row.bottom}; };

            painter.DrawStringInRect({row.left + kRowPadding, row.top, row.right, row.bottom},
                                     Shorten(painter, mod.name, style, kNameRight - kRowPadding), style, TextAlign::Left);
            painter.DrawStringInRect(rightAt(kStateRight), Tr(isOn ? kOn : kOff), style, TextAlign::Right);
            // Most mods have the usual priority, so only another one is worth a look.
            if (const int priority = installed_mods::Priority(mod); selected || priority != mod_loader::kDefaultPriority)
            {
                painter.DrawStringInRect(rightAt(kPriorityRight), std::to_string(priority), style, TextAlign::Right);
            }
        }

        void DrawScrollbar(Painter& painter, int visible, int count, float opacity)
        {
            const float x = kMargin + kListWidth + 24.0f;
            const float top = kTop + kHeadingHeight;
            const float height = static_cast<float>(visible) * kRowPitch - (kRowPitch - kRowHeight);
            const float unit = height / static_cast<float>(count);
            const float thumb = std::max(24.0f, unit * static_cast<float>(visible));
            const float passed = static_cast<float>(Current().top) / static_cast<float>(count - visible);
            const float thumbTop = top + (height - thumb) * passed;
            painter.FillRoundedRect({x, top, x + 6.0f, top + height}, 3.0f, kWhite.WithAlpha(50).Faded(opacity));
            painter.FillRoundedRect({x, thumbTop, x + 6.0f, thumbTop + thumb}, 3.0f, kWhite.Faded(opacity));
        }

        // --- The panel ------------------------------------------------------------------------------------------

        // What stands in the way of turning the mod on or off, or what happens then.
        std::string_view NoteFor(const Mod& mod)
        {
            static constexpr Text kItself{
                "This is ParallaxHUD itself. Turning it off would take this menu away.",
                "C'est ParallaxHUD lui-même. Le désactiver ferait disparaître ce menu.",
                "Das ist ParallaxHUD selbst. Ohne den Mod gäbe es dieses Menü nicht.",
                "È ParallaxHUD stesso. Disattivandolo sparirebbe questo menu.",
                "Es el propio ParallaxHUD. Desactivarlo haría desaparecer este menú.",
                "Це сам ParallaxHUD. Якщо його вимкнути, зникне й це меню.",
                "Это сам ParallaxHUD. Если его выключить, пропадёт и это меню.",
                "Este é o próprio ParallaxHUD. Desativá-lo faria este menu sumir.",
                "Bu ParallaxHUD'un kendisidir. Kapatmak bu menüyü kaldırır."};
            static constexpr Text kAllAreOff{
                "All mods are off: IgnoreAllMods is on in modloader.ini.",
                "Tous les mods sont désactivés\u00A0: IgnoreAllMods est activé dans modloader.ini.",
                "Alle Mods sind aus: In modloader.ini ist IgnoreAllMods eingeschaltet.",
                "Tutte le mod sono disattivate: IgnoreAllMods è attivo in modloader.ini.",
                "Todos los mods están desactivados: IgnoreAllMods está activo en modloader.ini.",
                "Усі моди вимкнені: у modloader.ini увімкнено IgnoreAllMods.",
                "Все моды выключены: в modloader.ini включён IgnoreAllMods.",
                "Todos os mods estão desativados: IgnoreAllMods está ligado no modloader.ini.",
                "Tüm modlar kapalı: modloader.ini içinde IgnoreAllMods açık."};
            static constexpr Text kName{
                "Mod Loader can't store the name of this folder. Rename the folder to turn the mod on or off here.",
                "Mod Loader ne peut pas enregistrer le nom de ce dossier. Renommez-le pour gérer ce mod ici.",
                "Mod Loader kann den Namen dieses Ordners nicht speichern. Benenne ihn um, um den Mod hier zu schalten.",
                "Mod Loader non può salvare il nome di questa cartella. Rinominala per gestire qui la mod.",
                "Mod Loader no puede guardar el nombre de esta carpeta. Cámbialo para gestionar aquí el mod.",
                "Mod Loader не може зберегти назву цієї теки. Перейменуйте її, щоб керувати модом звідси.",
                "Mod Loader не может сохранить название этой папки. Переименуйте её, чтобы управлять модом отсюда.",
                "O Mod Loader não consegue guardar o nome desta pasta. Renomeie a pasta para ativar ou desativar o "
                "mod aqui.",
                "Mod Loader bu klasörün adını kaydedemiyor. Modu buradan açıp kapatmak için klasör adını değiştirin."};
            static constexpr Text kRule{
                "A rule in modloader.ini decides about this mod. It can only be changed there.",
                "Une règle de modloader.ini décide pour ce mod. Elle ne se change que dans ce fichier.",
                "Über diesen Mod entscheidet eine Regel in modloader.ini. Sie lässt sich nur dort ändern.",
                "Per questa mod decide una regola in modloader.ini. Si può cambiare solo lì.",
                "Una regla de modloader.ini decide sobre este mod. Solo se puede cambiar allí.",
                "Про цей мод вирішує правило в modloader.ini. Змінити його можна лише там.",
                "Об этом моде решает правило в modloader.ini. Изменить его можно только там.",
                "Uma regra do modloader.ini decide sobre este mod. Só dá para mudar isso lá.",
                "Bu mod için modloader.ini dosyasındaki bir kural geçerli. Yalnızca oradan değiştirilebilir."};
            static constexpr Text kAfterRestart{
                "Has plugins or scripts: turning it on or off takes effect after restarting the game.",
                "Contient des plugins ou des scripts\u00A0: le changement s'applique après le redémarrage du jeu.",
                "Enthält Plugins oder Skripte: Die Änderung wirkt nach einem Neustart des Spiels.",
                "Contiene plugin o script: la modifica si applica dopo il riavvio del gioco.",
                "Tiene plugins o scripts: el cambio se aplica al reiniciar el juego.",
                "Має плагіни або скрипти: зміна набуде чинності після перезапуску гри.",
                "Содержит плагины или скрипты: изменение вступит в силу после перезапуска игры.",
                "Tem plugins ou scripts: ativar ou desativar só vale depois de reiniciar o jogo.",
                "Eklenti veya betik içeriyor: açıp kapatmak oyunu yeniden başlattıktan sonra geçerli olur."};
            static constexpr Text kAllAfterRestart{
                "Changes take effect after restarting the game: Auto Refresh is off in Mod Loader.",
                "Les changements s'appliquent après le redémarrage du jeu\u00A0: l'actualisation automatique de Mod Loader "
                "est désactivée.",
                "Änderungen wirken nach einem Neustart des Spiels: Die automatische Aktualisierung von Mod Loader ist aus.",
                "Le modifiche si applicano dopo il riavvio del gioco: l'aggiornamento automatico di Mod Loader è "
                "disattivato.",
                "Los cambios se aplican al reiniciar el juego: la actualización automática de Mod Loader está desactivada.",
                "Зміни набудуть чинності після перезапуску гри: у Mod Loader вимкнено автоматичне оновлення.",
                "Изменения вступят в силу после перезапуска игры: в Mod Loader выключено автоматическое обновление.",
                "As mudanças valem depois de reiniciar o jogo: Auto Refresh está desligado no Mod Loader.",
                "Değişiklikler oyunu yeniden başlattıktan sonra geçerli olur: Mod Loader'da Auto Refresh kapalı."};
            static constexpr Text kSoon{
                "Takes effect a moment after you leave this tab. Some files need a restart of the game.",
                "S'applique peu après avoir quitté cet onglet. Certains fichiers exigent un redémarrage du jeu.",
                "Wirkt kurz nach dem Verlassen dieses Tabs. Manche Dateien brauchen einen Neustart des Spiels.",
                "Si applica poco dopo aver lasciato questa scheda. Alcuni file richiedono il riavvio del gioco.",
                "Se aplica poco después de salir de esta pestaña. Algunos archivos requieren reiniciar el juego.",
                "Набуде чинності за мить після виходу з цієї вкладки. Деякі файли потребують перезапуску гри.",
                "Вступит в силу вскоре после выхода с этой вкладки. Некоторым файлам нужен перезапуск игры.",
                "Vale um instante depois de você sair desta aba. Alguns arquivos exigem reiniciar o jogo.",
                "Bu sekmeden çıktıktan kısa süre sonra geçerli olur. Bazı dosyalar oyunu yeniden başlatmayı "
                "gerektirir."};
            switch (Current().lock)
            {
            case Lock::Itself:
                return Tr(kItself);
            case Lock::AllAreOff:
                return Tr(kAllAreOff);
            case Lock::Name:
                return Tr(kName);
            case Lock::Rule:
                return Tr(kRule);
            case Lock::None:
                break;
            }
            if (!installed_mods::AppliesAtOnce())
            {
                return Tr(kAllAfterRestart);
            }
            return Tr(mod.contents && mod.contents->staysLoaded ? kAfterRestart : kSoon);
        }

        void DrawPanel(Painter& painter, const Mod& mod, float opacity)
        {
            static constexpr Text kPriority{"Priority: {}", "Priorité\u00A0: {}", "Priorität: {}", "Priorità: {}",
                                            "Prioridad: {}", "Пріоритет: {}", "Приоритет: {}", "Prioridade: {}",
                                            "Öncelik: {}"};
            static constexpr Text kAboutPriority{
                "If two mods replace the same file, the one with the higher priority wins. The usual one is 50.",
                "Si deux mods remplacent le même fichier, celui de plus haute priorité l'emporte. La valeur habituelle est "
                "50.",
                "Ersetzen zwei Mods dieselbe Datei, gewinnt der mit der höheren Priorität. Üblich ist 50.",
                "Se due mod sostituiscono lo stesso file, vince quella con priorità più alta. Il valore normale è 50.",
                "Si dos mods reemplazan el mismo archivo, gana el de mayor prioridad. El valor habitual es 50.",
                "Якщо два моди замінюють один файл, діє той, у якого пріоритет вищий. Звичайний — 50.",
                "Если два мода заменяют один файл, действует тот, у которого приоритет выше. Обычный — 50.",
                "Se dois mods substituem o mesmo arquivo, ganha o de maior prioridade. O normal é 50.",
                "İki mod aynı dosyayı değiştirirse önceliği yüksek olan geçerli olur. Standart değer 50'dir."};
            static constexpr Text kFiles{"Files: {}", "Fichiers\u00A0: {}", "Dateien: {}", "File: {}", "Archivos: {}",
                                         "Файлів: {}", "Файлов: {}", "Arquivos: {}", "Dosyalar: {}"};

            const float width = painter.GetCanvas().Width() - kMargin - kPanelLeft;
            const TextStyle title{fonts::Heading(), 44.0f, kWhite.Faded(opacity), 0.02f};
            const TextStyle strong{fonts::TextMedium(), 30.0f, kWhite.Faded(opacity), 0.0f};
            const TextStyle plain{fonts::Text(), 30.0f, kWhite.Faded(opacity), 0.0f};
            const TextStyle note{fonts::TextMedium(), 30.0f, kNote.Faded(opacity), 0.0f};

            painter.DrawString({kPanelLeft, kTop + 10.0f}, Shorten(painter, mod.name, title, width), title);
            const float line = kTop + 64.0f;
            painter.FillRect({kPanelLeft, line, kPanelLeft + width, line + 3.0f}, kWhite.WithAlpha(150).Faded(opacity));

            float y = line + 28.0f;
            const int priority = installed_mods::Priority(mod);
            painter.DrawString({kPanelLeft, y}, std::vformat(Tr(kPriority), std::make_format_args(priority)), strong);
            y = widgets::DrawParagraph(painter, {kPanelLeft, y + kLineHeight}, width, Tr(kAboutPriority), plain, kLineHeight);
            if (mod.contents)
            {
                y += 16.0f;
                painter.DrawString({kPanelLeft, y}, std::vformat(Tr(kFiles), std::make_format_args(mod.contents->files)),
                                   strong);
                y += kLineHeight;
            }
            widgets::DrawParagraph(painter, {kPanelLeft, y + 16.0f}, width, NoteFor(mod), note, kLineHeight);
        }

        // --- Input ----------------------------------------------------------------------------------------------

        void Move(int rows)
        {
            State& state = Current();
            const int count = static_cast<int>(installed_mods::Mods().size());
            if (count == 0 || rows == 0)
            {
                return;
            }
            // One step goes around the ends of the list, a jump stops there.
            state.row = std::abs(rows) == 1 ? (state.row + rows + count) % count
                                            : std::clamp(state.row + rows, 0, count - 1);
            Refresh();
        }
    }

    bool IsAvailable()
    {
        return installed_mods::HasModLoader();
    }

    void Open()
    {
        installed_mods::Read();
        Current() = {};
        Refresh();
    }

    void Close()
    {
        installed_mods::Save();
    }

    bool HandleInput()
    {
        constexpr int kPage = 10;
        constexpr int kAll = 1 << 20;

        installed_mods::LookInside(static_cast<std::size_t>(Current().row));

        if (menu_keys::Up())
        {
            Move(-1);
        }
        else if (menu_keys::Down())
        {
            Move(1);
        }
        else if (input::PressedOrRepeated(VK_PRIOR))
        {
            Move(-kPage);
        }
        else if (input::PressedOrRepeated(VK_NEXT))
        {
            Move(kPage);
        }
        else if (input::Pressed(VK_HOME))
        {
            Move(-kAll);
        }
        else if (input::Pressed(VK_END))
        {
            Move(kAll);
        }

        const Mod* mod = Selected();
        if (mod && Current().lock == Lock::None)
        {
            const bool less = input::PressedOrRepeated(VK_OEM_MINUS) || input::PressedOrRepeated(VK_SUBTRACT) ||
                              gamepad::PressedOrRepeated(Button::LT);
            const bool more = input::PressedOrRepeated(VK_OEM_PLUS) || input::PressedOrRepeated(VK_ADD) ||
                              gamepad::PressedOrRepeated(Button::RT);
            if (menu_keys::Accept() || input::Pressed(VK_LEFT) || input::Pressed(VK_RIGHT) ||
                gamepad::Pressed(Button::Left) || gamepad::Pressed(Button::Right))
            {
                installed_mods::Turn(*mod, !installed_mods::IsOn(*mod));
                Refresh();
            }
            else if (less != more)
            {
                installed_mods::SetPriority(*mod, installed_mods::Priority(*mod) + (more ? 1 : -1));
                Refresh();
            }
        }

        // On the other tabs these put the settings of the game back, which has nothing to do with the mods.
        return menu_keys::Extra() || menu_keys::Remove();
    }

    void Draw(Painter& painter, float opacity)
    {
        static constexpr Text kNoMods{"There are no mods in the folder modloader.",
                                      "Il n'y a aucun mod dans le dossier modloader.",
                                      "Im Ordner modloader sind keine Mods.",
                                      "Nella cartella modloader non ci sono mod.",
                                      "No hay mods en la carpeta modloader.",
                                      "У папці modloader немає модів.",
                                      "В папке modloader нет модов.", "Não há mods na pasta modloader.",
                                      "modloader klasöründe hiç mod yok."};
        State& state = Current();
        const std::span<const Mod> mods = installed_mods::Mods();
        DrawHeading(painter, opacity);
        const Mod* selected = Selected();
        if (!selected)
        {
            painter.DrawString({kMargin, kTop + kHeadingHeight + 24.0f}, Tr(kNoMods),
                               {fonts::Text(), 30.0f, kWhite.Faded(opacity), 0.0f});
            return;
        }

        // Scrolls just enough to show the selected row.
        const int count = static_cast<int>(mods.size());
        const int visible = std::min(VisibleRows(painter.GetCanvas()), count);
        state.top = std::clamp(state.top, std::max(0, state.row - visible + 1), std::min(state.row, count - visible));

        for (int i = 0; i < visible; ++i)
        {
            const int row = state.top + i;
            DrawRow(painter, mods[static_cast<std::size_t>(row)],
                    Rect::FromSize(kMargin, kTop + kHeadingHeight + static_cast<float>(i) * kRowPitch, kListWidth, kRowHeight),
                    row == state.row, opacity);
        }
        if (visible < count)
        {
            DrawScrollbar(painter, visible, count, opacity);
        }
        DrawPanel(painter, *selected, opacity);
    }

    std::span<const Prompt> Prompts()
    {
        static constexpr Text kTurnOn{"TURN ON", "ACTIVER", "EINSCHALTEN", "ATTIVA", "ACTIVAR", "УВІМКНУТИ", "ВКЛЮЧИТЬ",
                                      "ATIVAR", "AÇ"};
        static constexpr Text kTurnOff{"TURN OFF", "DÉSACTIVER", "AUSSCHALTEN", "DISATTIVA", "DESACTIVAR", "ВИМКНУТИ",
                                       "ВЫКЛЮЧИТЬ", "DESATIVAR", "KAPAT"};
        static constexpr Text kPriority{"PRIORITY", "PRIORITÉ", "PRIORITÄT", "PRIORITÀ", "PRIORIDAD", "ПРІОРИТЕТ",
                                        "ПРИОРИТЕТ", "PRIORIDADE", "ÖNCELİK"};
        static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                    "GERİ"};
        static constexpr std::array<Prompt, 3> kOnActive{{
            {kTurnOff, "ENTER", Button::A},
            {kPriority, "- +", Button::LT, Button::RT},
            {kBack, "BACKSPACE", Button::B},
        }};
        static constexpr std::array<Prompt, 3> kOnInactive{{
            {kTurnOn, "ENTER", Button::A},
            {kPriority, "- +", Button::LT, Button::RT},
            {kBack, "BACKSPACE", Button::B},
        }};
        static constexpr std::array<Prompt, 1> kOnLocked{{{kBack, "BACKSPACE", Button::B}}};

        const Mod* mod = Selected();
        if (!mod || Current().lock != Lock::None)
        {
            return kOnLocked;
        }
        if (installed_mods::IsOn(*mod))
        {
            return kOnActive;
        }
        return kOnInactive;
    }
}
