#include "games/sa/LoadScreen.h"

#include <plugin.h>

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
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
        };
        Question gQuestion = Question::None;

        std::string_view TownName(City city)
        {
            static constexpr Text kCountryside{"Countryside", "Campagne", "Auf dem Land", "Campagna", "Campo"};
            switch (city)
            {
            case City::LosSantos:
                return "Los Santos";
            case City::SanFierro:
                return "San Fierro";
            case City::LasVenturas:
                return "Las Venturas";
            case City::Countryside:
                break;
            }
            return Tr(kCountryside);
        }

        // The save in a row of the list, or nullptr for an empty slot. The saves come first, the most
        // recent one at the top.
        const SaveSlot* SaveInRow(int row)
        {
            const std::vector<SaveSlot>& saves = startup::Saves();
            return row < static_cast<int>(saves.size()) ? &saves[row] : nullptr;
        }

        // "Tagging Up Turf (2%)", or "Save 3" when the file doesn't tell.
        std::string Title(const SaveSlot& save)
        {
            static constexpr Text kSave{"Save", "Sauvegarde", "Spielstand", "Salvataggio", "Partida"};
            if (!save.info || save.info->name.empty())
            {
                return std::format("{} {}", Tr(kSave), save.slot);
            }
            return save.info->progress ? std::format("{} ({}%)", save.info->name, *save.info->progress)
                                       : save.info->name;
        }

        // --- Drawing ------------------------------------------------------------------------------

        void DrawHeader(Painter& painter, float opacity)
        {
            static constexpr Text kStory{"STORY /", "HISTOIRE /", "STORY /", "STORIA /", "HISTORIA /"};
            static constexpr Text kGame{"GAME /", "PARTIE /", "SPIEL /", "PARTITA /", "PARTIDA /"};
            static constexpr Text kLoadGame{"LOAD GAME", "CHARGER UNE PARTIE", "SPIEL LADEN", "CARICA PARTITA",
                                            "CARGAR PARTIDA"};
            painter.DrawString({kMargin, 72.0f}, Tr(gHost == Host::PauseMenu ? kGame : kStory),
                               {fonts::Heading(), 34.0f, kWhite.WithAlpha(170).Faded(opacity), 0.03f});
            painter.DrawString({kMargin, 112.0f}, Tr(kLoadGame),
                               {fonts::Heading(), 60.0f, kWhite.Faded(opacity), 0.02f});
        }

        void DrawList(Painter& painter, float width, float opacity)
        {
            static constexpr Text kEmpty{"Empty Slot", "Emplacement vide", "Leerer Platz", "Slot vuoto", "Ranura vacía"};
            for (int i = 0; i < kSlotCount; ++i)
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
                    ink = ink.WithAlpha(130);
                }
                ink = ink.Faded(opacity);
                painter.DrawStringInRect({row.left + kRowPadding, row.top, row.right, row.bottom},
                                         save ? Title(*save) : std::string(Tr(kEmpty)),
                                         {fonts::Text(), 29.0f, ink, 0.0f}, TextAlign::Left);

                if (save && save->info && save->info->date)
                {
                    const save::Date& date = *save->info->date;
                    painter.DrawStringInRect({row.left, row.top, row.left + width * kSolidPart, row.bottom},
                                             std::format("{}-{:02}-{:02}  {:02}:{:02}", date.year, date.month,
                                                         date.day, date.hour, date.minute),
                                             {fonts::Text(), 26.0f, ink, 0.0f}, TextAlign::Right);
                }
            }
            painter.DrawString({kMargin, kContentTop + kSlotCount * kRowPitch + 30.0f},
                               std::format("{} / {}", gRow + 1, kSlotCount),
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
                "El juego no ha podido cargar esta partida. Puede que el archivo esté dañado."};
            static constexpr Text kNotDeleted{"This save couldn't be deleted. Details are in the log.",
                                              "Impossible de supprimer cette sauvegarde. Détails dans le journal.",
                                              "Dieser Spielstand konnte nicht gelöscht werden. Details im Protokoll.",
                                              "Impossibile eliminare questo salvataggio. Dettagli nel registro.",
                                              "No se ha podido borrar esta partida. Detalles en el registro."};
            static constexpr Text kNoDetails{"The details of this save can't be read.",
                                             "Les détails de cette sauvegarde sont illisibles.",
                                             "Die Details dieses Spielstands sind nicht lesbar.",
                                             "I dettagli di questo salvataggio non sono leggibili.",
                                             "No se pueden leer los detalles de esta partida."};

            float y = widgets::DrawParagraph(painter, {left, kContentTop + 10.0f}, width,
                                             localization::Upper(Title(save)),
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
                // Only English saves have a summary; the others go straight to the place and the time.
                paragraph(missions::Summary(save.info->name), fonts::Text(), kWhite);
            }
            if (save.info)
            {
                paragraph(std::format("{}  ·  {:02}:{:02}", TownName(scenes::CityOf(*save.info)), save.info->hour,
                                      save.info->minute),
                          fonts::TextMedium(), kNote);
            }
        }

        std::span<const Prompt> CurrentPrompts()
        {
            static constexpr Text kLoad{"LOAD", "CHARGER", "LADEN", "CARICA", "CARGAR"};
            static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS"};
            static constexpr Text kDelete{"DELETE", "SUPPRIMER", "LÖSCHEN", "ELIMINA", "BORRAR"};
            static constexpr std::array<Prompt, 3> kOnSave{{
                {kLoad, "ENTER"},
                {kDelete, "DEL"},
                {kBack, "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 1> kOnEmptySlot{{
                {kBack, "BACKSPACE"},
            }};
            static constexpr Text kDeleteQuestion{"DELETE THIS SAVE?", "SUPPRIMER CETTE SAUVEGARDE\u00A0?",
                                                  "DIESEN SPIELSTAND LÖSCHEN?", "ELIMINARE QUESTO SALVATAGGIO?",
                                                  "¿BORRAR ESTA PARTIDA?"};
            static constexpr Text kLoadQuestion{"LOAD THIS SAVE? UNSAVED PROGRESS WILL BE LOST.",
                                            "CHARGER\u00A0? LA PROGRESSION NON SAUVEGARDÉE SERA PERDUE.",
                                            "LADEN? NICHT GESPEICHERTER FORTSCHRITT GEHT VERLOREN.",
                                            "CARICARE? I PROGRESSI NON SALVATI ANDRANNO PERSI.",
                                            "¿CARGAR? SE PERDERÁ EL PROGRESO NO GUARDADO."};
            static constexpr Text kYes{"YES", "OUI", "JA", "SÌ", "SÍ"};
            static constexpr Text kNo{"NO", "NON", "NEIN", "NO", "NO"};
            static constexpr std::array<Prompt, 3> kConfirmLoad{{
                {kLoadQuestion},
                {kYes, "ENTER"},
                {kNo, "BACKSPACE"},
            }};
            static constexpr std::array<Prompt, 3> kConfirmDelete{{
                {kDeleteQuestion},
                {kYes, "ENTER"},
                {kNo, "BACKSPACE"},
            }};
            switch (gQuestion)
            {
            case Question::Load:
                return kConfirmLoad;
            case Question::Delete:
                return kConfirmDelete;
            case Question::None:
                break;
            }
            if (SaveInRow(gRow))
            {
                return kOnSave;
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
        gUndeletableSlot = 0;
        gRow = 0;
    }

    void MarkDamaged(int slot)
    {
        gDamagedSlot = slot;
    }

    std::optional<Action> HandleInput(const Keys& keys)
    {
        if (gQuestion != Question::None)
        {
            if (!keys.accept && !keys.back)
            {
                return std::nullopt;
            }
            const Question question = gQuestion;
            gQuestion = Question::None;
            const SaveSlot* save = SaveInRow(gRow);
            if (keys.back || !save)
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

        if (keys.up)
        {
            gRow = (gRow - 1 + kSlotCount) % kSlotCount;
        }
        if (keys.down)
        {
            gRow = (gRow + 1) % kSlotCount;
        }
        const SaveSlot* save = SaveInRow(gRow);
        if (save && gHost == Host::StartScreen)
        {
            save_pictures::Update(*save);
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
        widgets::DrawPrompts(painter, CurrentPrompts(), opacity);
    }
}
