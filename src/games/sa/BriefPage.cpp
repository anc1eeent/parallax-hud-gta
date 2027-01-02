#include "games/sa/BriefPage.h"

#include <plugin.h>

#include <algorithm>
#include <array>
#include <vector>

#include "core/render/Canvas.h"
#include "games/sa/Brief.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameText.h"
#include "games/sa/Localization.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/Tabs.h"

namespace parallax::sa::brief_page
{
    namespace
    {
        using gamepad::Button;
        using localization::Text;
        using localization::Tr;
        using render::Painter;
        using render::Rect;
        using widgets::Prompt;

        constexpr float kTextSize = 29.0f;
        constexpr float kLineHeight = 42.0f;
        constexpr float kMessageGap = 28.0f;
        constexpr float kFirstGap = 18.0f; // below the line at the top

        // In the order of Section.
        constexpr std::array<Text, 4> kSections{{
            {"All", "Tout", "Alles", "Tutto", "Todo", "Усе", "Всё", "Tudo", "Tümü"},
            {"Dialogue", "Dialogues", "Dialoge", "Dialoghi", "Diálogos", "Діалоги", "Диалоги", "Diálogos",
             "Diyaloglar"},
            {"Help Text", "Aide", "Hilfetexte", "Aiuto", "Ayuda", "Підказки", "Подсказки", "Dicas", "Yardım"},
            {"Objectives", "Objectifs", "Ziele", "Obiettivi", "Objetivos", "Цілі", "Цели", "Objetivos", "Görevler"},
        }};

        struct State
        {
            int section = 0;
            tabs::Scroller scroller;

            // The messages of the section, broken into lines. Made again when something changes their size.
            std::vector<game_text::Paragraph> paragraphs;
            bool isLaidOut = false;
            float width = 0.0f;
            bool byGamepad = false;
            menu_keys::Style style = menu_keys::Style::Xbox;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        void ShowSection(int section)
        {
            State& state = Current();
            state.section = section;
            state.isLaidOut = false;
            state.scroller.ToEnd(); // the newest message is the last one
        }

        bool BelongsHere(const brief::Message& message)
        {
            switch (Current().section)
            {
            case 1:
                return message.kind == brief::Kind::Dialogue;
            case 2:
                return message.kind == brief::Kind::Help;
            case 3:
                return message.kind == brief::Kind::Objective;
            default:
                return true;
            }
        }

        void LayOut(const Painter& painter, float width)
        {
            State& state = Current();
            const bool byGamepad = menu_keys::ByGamepad();
            const menu_keys::Style style = menu_keys::ButtonStyle();
            if (state.isLaidOut && state.width == width && state.byGamepad == byGamepad && state.style == style)
            {
                return;
            }
            state.isLaidOut = true;
            state.width = width;
            state.byGamepad = byGamepad;
            state.style = style;
            state.paragraphs.clear();
            for (const brief::Message& message : brief::Messages())
            {
                if (BelongsHere(message))
                {
                    state.paragraphs.emplace_back(painter, game_text::Parse(message.text), kTextSize, kLineHeight, width);
                }
            }
        }
    }

    void Open()
    {
        ShowSection(0);
    }

    bool HandleInput(std::optional<render::Vec2> pointed)
    {
        State& state = Current();
        state.scroller.Scroll(menu_keys::Scroll());

        const int count = static_cast<int>(kSections.size());
        int section = state.section;
        const bool up = menu_keys::Up();
        const bool down = menu_keys::Down();
        if (up != down)
        {
            section = (section + (down ? 1 : -1) + count) % count;
        }
        else if (pointed)
        {
            section = tabs::ListRowAt(*pointed, count).value_or(section);
        }
        if (section == state.section)
        {
            return false;
        }
        ShowSection(section);
        return true;
    }

    int OpenSection()
    {
        return Current().section;
    }

    void Draw(Painter& painter)
    {
        State& state = Current();
        tabs::DrawList(painter, kSections, state.section);

        const Rect area = tabs::PageArea(painter.GetCanvas());
        LayOut(painter, area.Width());
        painter.FillRect({area.left, area.top - 2.0f, area.right, area.top}, render::colors::kWhite.WithAlpha(76));
        if (state.paragraphs.empty())
        {
            static constexpr Text kNothing{"Nothing yet. What people say and what missions ask for will be here.",
                                           "Rien pour l'instant. Les dialogues et les objectifs des missions seront ici.",
                                           "Noch nichts. Hier stehen später Dialoge und die Ziele der Missionen.",
                                           "Ancora niente. Qui ci saranno i dialoghi e gli obiettivi delle missioni.",
                                           "Nada todavía. Aquí estarán los diálogos y los objetivos de las misiones.",
                                           "Поки що порожньо. Тут будуть репліки людей і завдання місій.",
                                           "Пока пусто. Здесь будут реплики людей и задания миссий.",
                                           "Nada ainda. As falas das pessoas e os objetivos das missões vão "
                                           "aparecer aqui.",
                                           "Henüz bir şey yok. Karakterlerin konuşmaları ve görev hedefleri burada "
                                           "görünecek."};
            widgets::DrawParagraph(painter, {area.left, area.top + kFirstGap + 12.0f}, area.Width(), Tr(kNothing),
                                   {fonts::Text(), kTextSize, render::colors::kWhite.WithAlpha(190), 0.0f}, kLineHeight);
            return;
        }

        float height = kFirstGap;
        for (const game_text::Paragraph& paragraph : state.paragraphs)
        {
            height += paragraph.Height() + kMessageGap;
        }
        state.scroller.Update(height - kMessageGap, area.Height());

        float y = kFirstGap - state.scroller.Offset();
        for (const game_text::Paragraph& paragraph : state.paragraphs)
        {
            const float visibility = state.scroller.Visibility(y, y + paragraph.Height());
            if (visibility > 0.0f)
            {
                paragraph.Draw(painter, {area.left, area.top + y}, visibility);
            }
            y += paragraph.Height() + kMessageGap;
        }
        state.scroller.DrawBar(painter, area);
    }

    std::span<const Prompt> Prompts()
    {
        static constexpr Text kScroll{"SCROLL", "DÉFILER", "SCROLLEN", "SCORRI", "DESPLAZAR", "ГОРТАТИ", "ПРОКРУТИТЬ",
                                      "ROLAR", "KAYDIR"};
        static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                    "GERİ"};
        static constexpr std::array<Prompt, 2> kPrompts{{
            {kScroll, "WHEEL", Button::RightStick},
            {kBack, "BACKSPACE", Button::B},
        }};
        const std::span<const Prompt> all{kPrompts};
        return Current().scroller.IsNeeded() ? all : all.last(1);
    }
}
