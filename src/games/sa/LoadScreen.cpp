#include "games/sa/LoadScreen.h"

#include <plugin.h>
#include <CCheat.h>
#include <CClock.h>
#include <CTheZones.h>

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameStart.h"
#include "games/sa/Localization.h"
#include "games/sa/Missions.h"
#include "games/sa/SaveInfo.h"
#include "games/sa/SavePictures.h"
#include "games/sa/Scenes.h"
#include "games/sa/ScreenBackground.h"
#include "games/sa/StartupLoad.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::load_screen
{
    namespace
    {
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using scenes::City;
        using startup::SaveSlot;
        using gamepad::Button;
        using widgets::kMargin;
        using widgets::Prompt;

        constexpr int kSlotCount = 8;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kNote = Color::FromHex(0xD9F2B5);
        constexpr Color kWarning = Color::FromHex(0xFFD08A);

        // Layout in virtual units (1920x1080 reference). The list takes a fixed share of the width, so
        // there is room for the panel on a 4:3 screen too.
        constexpr float kContentTop = 232.0f;
        constexpr float kListShare = 0.555f;
        constexpr float kMaxListWidth = 960.0f;
        constexpr float kPanelGap = 104.0f;
        constexpr float kMaxPanelWidth = 664.0f;
        constexpr float kRowHeight = 64.0f;
        constexpr float kRowPitch = 66.0f;
        constexpr float kRowPadding = 24.0f;
        // The solid part of the selected row's white bar; the date ends inside it.
        constexpr float kSolidPart = 0.875f;

        Host gHost = Host::StartScreen;
        int gRow = 0;
        int gDamagedSlot = 0;     // a save the game refused to load
        int gUndeletableSlot = 0; // a save Windows refused to delete

        // A question about the selected save.
        enum class Question
        {
            None,
            Load,
            Delete,
            Overwrite,
            Cheats, // the game warns before it saves a game in which cheats were used
        };
        Question gQuestion = Question::None;

        enum class Saving
        {
            NotYet,
            Done,
            Failed,
        };
        Saving gSaving = Saving::NotYet;

        constexpr Text kAutosave{"Autosave", "Sauvegarde auto", "Autosave", "Salvataggio auto", "Autoguardado",
                                 "Автозбереження", "Автосохранение", "Salvamento automático", "Otomatik Kayıt"};

        std::string_view TownName(City city)
        {
            static constexpr Text kCountryside{"Countryside", "Campagne", "Auf dem Land", "Campagna", "Campo",
                                               "За містом", "За городом", "Interior", "Kırsal"};
            static constexpr Text kLosSantos{localization::Same("Los Santos", "Лос-Сантос", "Лос-Сантос")};
            static constexpr Text kSanFierro{localization::Same("San Fierro", "Сан-Фієрро", "Сан-Фиерро")};
            static constexpr Text kLasVenturas{localization::Same("Las Venturas", "Лас-Вентурас", "Лас-Вентурас")};
            switch (city)
            {
            case City::LosSantos:
                return Tr(kLosSantos);
            case City::SanFierro:
                return Tr(kSanFierro);
            case City::LasVenturas:
                return Tr(kLasVenturas);
            case City::Countryside:
                break;
            }
            return Tr(kCountryside);
        }

        // The player can't save over the autosave.
        bool IsListed(const SaveSlot& save)
        {
            return gHost != Host::SavePoint || save.slot != game_start::kAutosaveSlot;
        }

        // The save in a row of the list, or nullptr for an empty slot. The saves come first, the most
        // recent one at the top.
        const SaveSlot* SaveInRow(int row)
        {
            for (const SaveSlot& save : startup::Saves())
            {
                if (IsListed(save) && row-- == 0)
                {
                    return &save;
                }
            }
            return nullptr;
        }

        // The game's slots, and one more row while there is an autosave.
        int RowCount()
        {
            const bool withAutosave =
                gHost != Host::SavePoint &&
                std::ranges::contains(startup::Saves(), game_start::kAutosaveSlot, &SaveSlot::slot);
            return kSlotCount + (withAutosave ? 1 : 0);
        }

        // The save slot (1-8) of a row. The empty rows at the end stand for the free slots in their order.
        int SlotInRow(int row)
        {
            if (const SaveSlot* save = SaveInRow(row))
            {
                return save->slot;
            }
            const std::vector<SaveSlot>& saves = startup::Saves();
            int free = row - static_cast<int>(std::ranges::count_if(saves, &IsListed));
            for (int slot = 1; slot <= kSlotCount; ++slot)
            {
                if (std::ranges::find(saves, slot, &SaveSlot::slot) == saves.end() && free-- == 0)
                {
                    return slot;
                }
            }
            return kSlotCount;
        }

        // "2026-12-30  11:42"
        std::string DateText(const save::Date& date)
        {
            return std::format("{}-{:02}-{:02}  {:02}:{:02}", date.year, date.month, date.day, date.hour, date.minute);
        }

        // "Tagging Up Turf (2%)", or "Autosave  ·  Tagging Up Turf (2%)"
        std::string Title(const SaveSlot& save)
        {
            std::string name = Name(save);
            if (save.slot == game_start::kAutosaveSlot && name != Tr(kAutosave))
            {
                name = std::format("{}  ·  {}", Tr(kAutosave), name);
            }
            return save.info && save.info->progress ? std::format("{} ({}%)", name, *save.info->progress) : name;
        }

        // --- Drawing ------------------------------------------------------------------------------

        void DrawHeader(Painter& painter, float opacity)
        {
            static constexpr Text kStory{"STORY /", "HISTOIRE /", "STORY /", "STORIA /", "HISTORIA /", "СЮЖЕТ /",
                                         "СЮЖЕТ /", "HISTÓRIA /", "HİKÂYE /"};
            static constexpr Text kGame{"GAME /", "PARTIE /", "SPIEL /", "PARTITA /", "PARTIDA /", "ГРА /", "ИГРА /",
                                        "JOGO /", "OYUN /"};
            static constexpr Text kLoadGame{"LOAD GAME", "CHARGER UNE PARTIE", "SPIEL LADEN", "CARICA PARTITA",
                                            "CARGAR PARTIDA", "ЗАВАНТАЖИТИ ГРУ", "ЗАГРУЗИТЬ ИГРУ", "CARREGAR JOGO",
                                            "OYUN YÜKLE"};
            static constexpr Text kSaveGame{"SAVE GAME", "SAUVEGARDER", "SPIEL SPEICHERN", "SALVA PARTITA",
                                            "GUARDAR PARTIDA", "ЗБЕРЕГТИ ГРУ", "СОХРАНИТЬ ИГРУ", "SALVAR JOGO",
                                            "OYUNU KAYDET"};
            painter.DrawString({kMargin, 72.0f}, Tr(gHost == Host::StartScreen ? kStory : kGame),
                               {fonts::Heading(), 34.0f, kWhite.WithAlpha(170).Faded(opacity), 0.03f});
            painter.DrawString({kMargin, 112.0f}, Tr(gHost == Host::SavePoint ? kSaveGame : kLoadGame),
                               {fonts::Heading(), 60.0f, kWhite.Faded(opacity), 0.02f});
        }

        void DrawList(Painter& painter, float width, float opacity)
        {
            static constexpr Text kEmpty{"Empty Slot", "Emplacement vide", "Leerer Platz", "Slot vuoto", "Ranura vacía",
                                         "Порожньо", "Пусто", "Espaço vazio", "Boş Yuva"};
            const int rows = RowCount();
            for (int i = 0; i < rows; ++i)
            {
                const Rect row = Rect::FromSize(kMargin, kContentTop + i * kRowPitch, width, kRowHeight);
                const bool selected = i == gRow;
                if (selected)
                {
                    widgets::DrawHighlight(painter, row, kSolidPart, opacity);
                }
                else
                {
                    widgets::DrawLine(painter, row.left, row.right, row.bottom + 1.0f, opacity);
                }

                const SaveSlot* save = SaveInRow(i);
                Color ink = selected ? widgets::kInk : kWhite;
                if (!save)
                {
                    ink = ink.WithAlpha(gHost == Host::SavePoint ? 200 : 130); // to save, an empty slot is as good as any
                }
                ink = ink.Faded(opacity);
                const std::string title = save ? Title(*save) : std::string(Tr(kEmpty));
                render::TextStyle style{fonts::Text(), 29.0f, ink, 0.0f};
                if (save && save->info && save->info->date)
                {
                    const render::TextStyle dateStyle{fonts::Text(), 26.0f, ink, 0.0f};
                    const std::string date = DateText(*save->info->date);
                    painter.DrawStringInRect({row.left, row.top, row.left + width * kSolidPart, row.bottom}, date,
                                             dateStyle, TextAlign::Right);
                    const float room = width * kSolidPart - painter.MeasureString(date, dateStyle) - kRowPadding * 2.0f;
                    style = widgets::Fitting(painter, title, style, room);
                }
                painter.DrawStringInRect({row.left + kRowPadding, row.top, row.right, row.bottom}, title, style,
                                         TextAlign::Left);
            }
            painter.DrawString({kMargin, kContentTop + rows * kRowPitch + 30.0f},
                               std::format("{} / {}", gRow + 1, rows),
                               {fonts::Text(), 24.0f, kWhite.WithAlpha(190).Faded(opacity), 0.0f});
        }

        // The selected save: its title, the town's picture, what happened in the mission, where and when.
        void DrawPanel(Painter& painter, const SaveSlot& save, float left, float width, float opacity)
        {
            static constexpr Text kDamaged{
                "The game couldn't load this save. The file may be damaged.",
                "Le jeu n'a pas pu charger cette sauvegarde. Le fichier est peut-être endommagé.",
                "Das Spiel konnte diesen Spielstand nicht laden. Die Datei ist vielleicht beschädigt.",
                "Il gioco non ha potuto caricare questo salvataggio. Il file potrebbe essere danneggiato.",
                "El juego no ha podido cargar esta partida. Puede que el archivo esté dañado.",
                "Гра не змогла завантажити це збереження. Можливо, файл пошкоджено.",
                "Игра не смогла загрузить это сохранение. Возможно, файл повреждён.",
                "O jogo não conseguiu carregar este jogo salvo. O arquivo pode estar danificado.",
                "Oyun bu kaydı yükleyemedi. Dosya bozulmuş olabilir."};
            static constexpr Text kNotDeleted{"This save couldn't be deleted. Details are in the log.",
                                              "Impossible de supprimer cette sauvegarde. Détails dans le journal.",
                                              "Dieser Spielstand konnte nicht gelöscht werden. Details im Protokoll.",
                                              "Impossibile eliminare questo salvataggio. Dettagli nel registro.",
                                              "No se ha podido borrar esta partida. Detalles en el registro.",
                                              "Не вдалося видалити це збереження. Подробиці в журналі.",
                                              "Не удалось удалить это сохранение. Подробности в журнале.",
                                              "Não foi possível excluir este jogo salvo. Os detalhes estão no log.",
                                              "Bu kayıt silinemedi. Ayrıntılar günlük dosyasında."};
            static constexpr Text kNoDetails{"The details of this save can't be read.",
                                             "Les détails de cette sauvegarde sont illisibles.",
                                             "Die Details dieses Spielstands sind nicht lesbar.",
                                             "I dettagli di questo salvataggio non sono leggibili.",
                                             "No se pueden leer los detalles de esta partida.",
                                             "Не вдалося прочитати відомості про це збереження.",
                                             "Не удалось прочитать сведения об этом сохранении.",
                                             "Não é possível ler os detalhes deste jogo salvo.",
                                             "Bu kaydın ayrıntıları okunamıyor."};

            float y = widgets::DrawParagraph(painter, {left, kContentTop + 10.0f}, width,
                                             localization::Capitals(Title(save)),
                                             {fonts::Heading(), 44.0f, kWhite.Faded(opacity), 0.03f}, 52.0f);
            painter.FillRect({left, y + 2.0f, left + width, y + 5.0f}, kWhite.WithAlpha(150).Faded(opacity));
            y += 24.0f;

            if (save.info)
            {
                y += save_pictures::Draw(painter, {left, y}, width, save, opacity);
            }
            y += 24.0f;

            const auto paragraph = [&](std::string_view text, const render::Font* font, Color color)
            {
                if (text.empty())
                {
                    return;
                }
                y = widgets::DrawParagraph(painter, {left, y}, width, text, {font, 28.0f, color.Faded(opacity), 0.0f},
                                           40.0f) + 12.0f;
            };
            if (save.slot == gDamagedSlot)
            {
                paragraph(Tr(kDamaged), fonts::TextMedium(), kWarning);
            }
            else if (save.slot == gUndeletableSlot)
            {
                paragraph(Tr(kNotDeleted), fonts::TextMedium(), kWarning);
            }
            else if (!save.info)
            {
                paragraph(Tr(kNoDetails), fonts::Text(), kWhite);
            }
            else
            {
                // Without a summary it goes straight to the place and the time.
                paragraph(missions::Summary(save.info->name), fonts::Text(), kWhite);
            }
            if (save.info)
            {
                paragraph(PlaceAndTime(*save.info), fonts::TextMedium(), kNote);
            }
        }

        // An empty slot at a save point: what will be in it.
        void DrawNewSave(Painter& painter, float left, float width, float opacity)
        {
            static constexpr Text kNewSave{"New Save", "Nouvelle sauvegarde", "Neuer Spielstand", "Nuovo salvataggio",
                                           "Nueva partida guardada", "Нове збереження", "Новое сохранение",
                                           "Novo jogo salvo", "Yeni Kayıt"};
            static constexpr Text kHere{"Your game will be saved here.", "Votre partie sera sauvegardée ici.",
                                        "Hier wird dein Spiel gespeichert.", "La partita verrà salvata qui.",
                                        "Tu partida se guardará aquí.", "Тут буде збережено вашу гру.",
                                        "Здесь будет сохранена ваша игра.", "Seu jogo será salvo aqui.",
                                        "Oyununuz buraya kaydedilecek."};
            float y = widgets::DrawParagraph(painter, {left, kContentTop + 10.0f}, width,
                                             localization::Capitals(Tr(kNewSave)),
                                             {fonts::Heading(), 44.0f, kWhite.Faded(opacity), 0.03f}, 52.0f);
            painter.FillRect({left, y + 2.0f, left + width, y + 5.0f}, kWhite.WithAlpha(150).Faded(opacity));
            y = widgets::DrawParagraph(painter, {left, y + 48.0f}, width, Tr(kHere),
                                       {fonts::Text(), 28.0f, kWhite.Faded(opacity), 0.0f}, 40.0f);
            save::Info now;
            now.level = static_cast<int>(CTheZones::m_CurrLevel); // the player is indoors, and this is the town outside
            now.hour = CClock::ms_nGameClockHours;
            now.minute = CClock::ms_nGameClockMinutes;
            painter.DrawString({left, y + 12.0f}, PlaceAndTime(now),
                               {fonts::TextMedium(), 28.0f, kNote.Faded(opacity), 0.0f});
        }

        // Under the list: whether the game has been saved.
        void DrawResult(Painter& painter, float width, float opacity)
        {
            if (gSaving == Saving::NotYet)
            {
                return;
            }
            static constexpr Text kFailed{
                "The game couldn't be saved. Is there room on the disk? Try another slot.",
                "Impossible de sauvegarder. Reste-t-il de la place sur le disque\u00A0? Essayez un autre emplacement.",
                "Das Spiel konnte nicht gespeichert werden. Ist noch Platz auf der Festplatte? Versuche einen anderen Platz.",
                "Impossibile salvare la partita. C'è spazio sul disco? Prova un altro slot.",
                "No se ha podido guardar la partida. ¿Queda espacio en el disco? Prueba con otra ranura.",
                "Не вдалося зберегти гру. Чи є місце на диску? Спробуйте інший слот.",
                "Не удалось сохранить игру. Есть ли место на диске? Попробуйте другой слот.",
                "Não foi possível salvar o jogo. Há espaço no disco? Tente outro espaço.",
                "Oyun kaydedilemedi. Diskte yer var mı? Başka bir yuva deneyin."};
            constexpr float kTop = kContentTop + kSlotCount * kRowPitch + 74.0f;
            if (gSaving == Saving::Failed)
            {
                widgets::DrawParagraph(painter, {kMargin, kTop + 10.0f}, width, Tr(kFailed),
                                       {fonts::TextMedium(), 29.0f, kWarning.Faded(opacity), 0.0f}, 40.0f);
                return;
            }
            widgets::DrawSaved(painter, {kMargin, kTop}, opacity, false);
        }

        // --- Questions ----------------------------------------------------------------------------

        // Draws the open question about the selected save.
        void DrawQuestion(Painter& painter, float opacity)
        {
            static constexpr Text kLoad{"Load this save?", "Charger cette sauvegarde\u00A0?", "Diesen Spielstand laden?",
                                        "Caricare questo salvataggio?", "¿Cargar esta partida?",
                                        "Завантажити це збереження?", "Загрузить это сохранение?",
                                        "Carregar este jogo salvo?", "Bu kayıt yüklensin mi?"};
            static constexpr Text kDelete{"Delete this save?", "Supprimer cette sauvegarde\u00A0?",
                                          "Diesen Spielstand löschen?", "Eliminare questo salvataggio?",
                                          "¿Borrar esta partida?", "Видалити це збереження?", "Удалить это сохранение?",
                                          "Excluir este jogo salvo?", "Bu kayıt silinsin mi?"};
            static constexpr Text kToRecycleBin{"“{}” will be moved to the Recycle Bin.", "« {} » ira dans la Corbeille.",
                                                "„{}“ kommt in den Papierkorb.", "“{}” andrà nel Cestino.",
                                                "«{}» irá a la Papelera de reciclaje.",
                                                "«{}» потрапить до Кошика.", "«{}» попадёт в Корзину.",
                                                "“{}” irá para a Lixeira.", "“{}” Geri Dönüşüm Kutusu'na taşınacak."};
            static constexpr Text kOverwrite{"Overwrite this save?", "Écraser cette sauvegarde\u00A0?",
                                             "Diesen Spielstand überschreiben?", "Sovrascrivere questo salvataggio?",
                                             "¿Sobrescribir esta partida?", "Перезаписати це збереження?",
                                             "Перезаписать это сохранение?", "Substituir este jogo salvo?",
                                             "Bu kaydın üzerine yazılsın mı?"};
            static constexpr Text kReplaced{"“{}” will be replaced. This can't be undone.",
                                            "« {} » sera remplacée. C'est irréversible.",
                                            "„{}“ wird ersetzt. Das lässt sich nicht rückgängig machen.",
                                            "“{}” verrà sostituito. Non si può annullare.",
                                            "«{}» se reemplazará. No se puede deshacer.",
                                            "«{}» буде замінено. Повернути його не вийде.",
                                            "«{}» будет заменено. Вернуть его не получится.",
                                            "“{}” será substituído. Não dá para desfazer.",
                                            "“{}” değiştirilecek. Bu işlem geri alınamaz."};
            static constexpr Text kCheats{"Cheats were used", "Des codes ont été utilisés", "Es wurden Cheats benutzt",
                                          "Sono stati usati dei trucchi", "Se han usado trucos", "Використано чит-коди",
                                          "Использованы чит-коды", "Trapaças foram usadas", "Hile kullanıldı"};
            static constexpr Text kCheatsHarm{
                "They can damage this game for good. Better keep an older save and use an empty slot.",
                "Ils peuvent abîmer cette partie pour de bon. Gardez plutôt une ancienne sauvegarde et prenez un emplacement vide.",
                "Sie können dieses Spiel dauerhaft beschädigen. Behalte lieber einen älteren Spielstand und nimm einen leeren Platz.",
                "Possono rovinare questa partita per sempre. Meglio tenere un salvataggio più vecchio e usare uno slot vuoto.",
                "Pueden dañar esta partida para siempre. Mejor conserva una anterior y usa una ranura vacía.",
                "Вони можуть назавжди зіпсувати цю гру. Краще лишити старіше збереження й узяти порожній слот.",
                "Они могут навсегда испортить эту игру. Лучше оставить старое сохранение и взять пустой слот.",
                "Elas podem danificar este jogo para sempre. Melhor manter um jogo salvo mais antigo e usar um "
                "espaço vazio.",
                "Hileler bu kayda kalıcı olarak zarar verebilir. Eski bir kaydı koruyup boş bir yuva kullanmanız "
                "daha iyidir."};
            static constexpr Text kSaveAnyway{"SAVE ANYWAY", "SAUVEGARDER QUAND MÊME", "TROTZDEM SPEICHERN",
                                              "SALVA COMUNQUE", "GUARDAR IGUALMENTE", "ВСЕ ОДНО ЗБЕРЕГТИ",
                                              "ВСЁ РАВНО СОХРАНИТЬ", "SALVAR MESMO ASSIM", "YİNE DE KAYDET"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                        "GERİ"};
            static constexpr std::array<Prompt, 2> kOnCheats{{
                {kSaveAnyway, "ENTER", Button::A},
                {kBack, "BACKSPACE", Button::B},
            }};

            const SaveSlot* save = SaveInRow(gRow);
            const std::string title = save ? Title(*save) : std::string();
            const auto withTitle = [&](const Text& text) { return std::vformat(Tr(text), std::make_format_args(title)); };
            switch (gQuestion)
            {
            case Question::Load:
                widgets::DrawQuestion(painter, kLoad, Tr(widgets::kProgressLost), widgets::YesOrNo(), opacity);
                break;
            case Question::Delete:
                widgets::DrawQuestion(painter, kDelete, withTitle(kToRecycleBin), widgets::YesOrNo(), opacity);
                break;
            case Question::Overwrite:
                widgets::DrawQuestion(painter, kOverwrite, withTitle(kReplaced), widgets::YesOrNo(), opacity);
                break;
            case Question::Cheats:
            {
                std::string text(Tr(kCheatsHarm));
                if (save)
                {
                    text += ' ' + withTitle(kReplaced);
                }
                widgets::DrawQuestion(painter, kCheats, text, kOnCheats, opacity);
                break;
            }
            case Question::None:
                break;
            }
        }

        std::span<const Prompt> CurrentPrompts()
        {
            static constexpr Text kLoad{"LOAD", "CHARGER", "LADEN", "CARICA", "CARGAR", "ЗАВАНТАЖИТИ", "ЗАГРУЗИТЬ",
                                        "CARREGAR", "YÜKLE"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                        "GERİ"};
            static constexpr Text kDelete{"DELETE", "SUPPRIMER", "LÖSCHEN", "ELIMINA", "BORRAR", "ВИДАЛИТИ",
                                          "УДАЛИТЬ", "EXCLUIR", "SİL"};
            static constexpr Text kOverwrite{"OVERWRITE", "ÉCRASER", "ÜBERSCHREIBEN", "SOVRASCRIVI", "SOBRESCRIBIR",
                                             "ПЕРЕЗАПИСАТИ", "ПЕРЕЗАПИСАТЬ", "SUBSTITUIR", "ÜZERİNE YAZ"};
            static constexpr Text kSave{"SAVE", "SAUVEGARDER", "SPEICHERN", "SALVA", "GUARDAR", "ЗБЕРЕГТИ", "СОХРАНИТЬ",
                                        "SALVAR", "KAYDET"};
            static constexpr Text kContinue{"CONTINUE", "CONTINUER", "FORTSETZEN", "CONTINUA", "CONTINUAR", "ПРОДОВЖИТИ",
                                            "ПРОДОЛЖИТЬ", "CONTINUAR", "DEVAM ET"};
            static constexpr std::array<Prompt, 3> kOnSave{{
                {kLoad, "ENTER", Button::A},
                {kDelete, "DEL", Button::X},
                {kBack, "BACKSPACE", Button::B},
            }};
            static constexpr std::array<Prompt, 1> kOnEmptySlot{{
                {kBack, "BACKSPACE", Button::B},
            }};
            static constexpr std::array<Prompt, 3> kOverSave{{
                {kOverwrite, "ENTER", Button::A},
                {kDelete, "DEL", Button::X},
                {kBack, "BACKSPACE", Button::B},
            }};
            static constexpr std::array<Prompt, 2> kIntoEmptySlot{{
                {kSave, "ENTER", Button::A},
                {kBack, "BACKSPACE", Button::B},
            }};
            static constexpr std::array<Prompt, 1> kAfterSaving{{
                {kContinue, "ENTER", Button::A},
            }};
            if (gSaving == Saving::Done)
            {
                return kAfterSaving;
            }
            const bool saves = gHost == Host::SavePoint;
            if (SaveInRow(gRow))
            {
                return saves ? kOverSave : kOnSave;
            }
            if (saves)
            {
                return kIntoEmptySlot;
            }
            return kOnEmptySlot;
        }

        void DeleteSave(int slot)
        {
            save_pictures::Cancel();
            const bool deleted = startup::Delete(slot);
            gUndeletableSlot = deleted ? 0 : slot;
            if (deleted && gDamagedSlot == slot)
            {
                gDamagedSlot = 0;
            }
            gRow = std::min(gRow, RowCount() - 1); // the row of an autosave goes with it
        }
    }

    void Install()
    {
        missions::Install();
        save_pictures::Install();
    }

    void Open(Host host)
    {
        startup::Refresh();
        gHost = host;
        gQuestion = Question::None;
        gSaving = Saving::NotYet;
        gUndeletableSlot = 0;
        gRow = 0;
    }

    void MarkDamaged(int slot)
    {
        gDamagedSlot = slot;
    }

    void ShowSaved(bool saved)
    {
        gSaving = saved ? Saving::Done : Saving::Failed;
        startup::Refresh();
        if (saved)
        {
            gRow = 0; // it is the most recent one
            if (const SaveSlot* save = SaveInRow(0); save && save->slot == gDamagedSlot)
            {
                gDamagedSlot = 0; // the damaged file is gone now
            }
        }
    }

    std::optional<Action> HandleInput(const Keys& keys)
    {
        if (gSaving == Saving::Done)
        {
            return keys.accept || keys.back ? std::optional(Action{Action::Kind::Back}) : std::nullopt;
        }
        if (gQuestion != Question::None)
        {
            if (!keys.accept && !keys.back)
            {
                return std::nullopt;
            }
            const Question question = gQuestion;
            gQuestion = Question::None;
            if (keys.back)
            {
                return std::nullopt;
            }
            if (question == Question::Overwrite || question == Question::Cheats)
            {
                return Action{Action::Kind::Save, SlotInRow(gRow)};
            }
            const SaveSlot* save = SaveInRow(gRow);
            if (!save)
            {
                return std::nullopt;
            }
            if (question == Question::Load)
            {
                return Action{Action::Kind::Load, save->slot};
            }
            DeleteSave(save->slot);
            return std::nullopt;
        }

        if (keys.up || keys.down)
        {
            gSaving = Saving::NotYet; // an old failure
        }
        if (keys.up)
        {
            gRow = (gRow - 1 + RowCount()) % RowCount();
        }
        if (keys.down)
        {
            gRow = (gRow + 1) % RowCount();
        }
        const SaveSlot* save = SaveInRow(gRow);
        if (save && gHost == Host::StartScreen)
        {
            save_pictures::Update(*save);
        }
        if (keys.accept && gHost == Host::SavePoint)
        {
            if (CCheat::m_bHasPlayerCheated)
            {
                gQuestion = Question::Cheats;
                return std::nullopt;
            }
            if (save)
            {
                gQuestion = Question::Overwrite;
                return std::nullopt;
            }
            return Action{Action::Kind::Save, SlotInRow(gRow)};
        }
        if (save && keys.accept)
        {
            if (gHost == Host::PauseMenu)
            {
                gQuestion = Question::Load;
                return std::nullopt;
            }
            save_pictures::Cancel();
            return Action{Action::Kind::Load, save->slot};
        }
        if (save && keys.remove)
        {
            gQuestion = Question::Delete;
            return std::nullopt;
        }
        if (keys.back)
        {
            save_pictures::Cancel();
            return Action{Action::Kind::Back};
        }
        return std::nullopt;
    }

    void Draw(render::Painter& painter, float opacity)
    {
        const float content = painter.GetCanvas().Width() - kMargin * 2.0f;
        const float listWidth = std::min(kMaxListWidth, content * kListShare);
        const float panelLeft = kMargin + listWidth + kPanelGap;
        const float panelWidth = std::min(kMaxPanelWidth, kMargin + content - panelLeft);

        screen_background::Draw(painter, opacity);
        DrawHeader(painter, opacity);
        DrawList(painter, listWidth, opacity);
        if (const SaveSlot* save = SaveInRow(gRow))
        {
            DrawPanel(painter, *save, panelLeft, panelWidth, opacity);
        }
        else if (gHost == Host::SavePoint)
        {
            DrawNewSave(painter, panelLeft, panelWidth, opacity);
        }
        DrawResult(painter, listWidth, opacity);
        if (gQuestion == Question::None)
        {
            widgets::DrawPrompts(painter, CurrentPrompts(), opacity);
        }
        else
        {
            DrawQuestion(painter, opacity);
        }
    }

    std::string Name(const SaveSlot& save)
    {
        static constexpr Text kSave{"Save", "Sauvegarde", "Spielstand", "Salvataggio", "Partida", "Збереження",
                                    "Сохранение", "Jogo salvo", "Kayıt"};
        if (!save.info || save.info->name.empty())
        {
            return save.slot == game_start::kAutosaveSlot ? std::string(Tr(kAutosave))
                                                          : std::format("{} {}", Tr(kSave), save.slot);
        }
        return missions::Name(save.info->name);
    }

    std::string PlaceAndTime(const save::Info& info)
    {
        return std::format("{}  ·  {:02}:{:02}", TownName(scenes::CityOf(info)), info.hour, info.minute);
    }
}
