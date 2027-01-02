#include "games/sa/StatsPage.h"

#include <plugin.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/Localization.h"
#include "games/sa/MenuKeys.h"
#include "games/sa/Stats.h"
#include "games/sa/Tabs.h"

namespace parallax::sa::stats_page
{
    namespace
    {
        using gamepad::Button;
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using stats::Line;
        using stats::Section;
        using widgets::Prompt;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kGroove = widgets::kInk.WithAlpha(128);
        constexpr Color kFill = Color::FromHex(0xA6DB72);

        // Layout in virtual units (1920x1080 reference).
        constexpr float kHeadingHeight = 58.0f;
        constexpr float kHeadingSize = 40.0f;
        constexpr float kBlockGap = 34.0f;
        constexpr float kLabelSize = 31.0f;
        constexpr float kRowHeight = 56.0f;
        constexpr float kBarPitch = 69.0f;
        constexpr float kBarHeight = 10.0f;
        constexpr float kColumnGap = 48.0f;
        constexpr float kMeasureWidth = 260.0f;
        constexpr float kMeasureValueWidth = 130.0f;
        constexpr float kProgressHeight = 128.0f;

        // The first one is the mod's own, the others are in the order of stats::Section.
        constexpr std::array<Text, 9> kSections{{
            {"Overview", "Aperçu", "Überblick", "Panoramica", "Resumen", "Огляд", "Обзор", "Visão geral",
             "Genel Bakış"},
            {"Player", "Joueur", "Spieler", "Giocatore", "Jugador", "Гравець", "Игрок", "Jogador", "Oyuncu"},
            {"Money", "Argent", "Geld", "Denaro", "Dinero", "Гроші", "Деньги", "Dinheiro", "Para"},
            {"Weapons", "Armes", "Waffen", "Armi", "Armas", "Зброя", "Оружие", "Armas", "Silahlar"},
            {"Crimes", "Crimes", "Verbrechen", "Crimini", "Crímenes", "Злочини", "Преступления", "Crimes", "Suçlar"},
            {"Gangs", "Gangs", "Gangs", "Gang", "Bandas", "Банди", "Банды", "Gangues", "Çeteler"},
            {"Achievements", "Exploits", "Erfolge", "Imprese", "Logros", "Досягнення", "Достижения", "Conquistas",
             "Başarımlar"},
            {"Missions", "Missions", "Missionen", "Missioni", "Misiones", "Місії", "Миссии", "Missões", "Görevler"},
            {"Misc", "Divers", "Verschiedenes", "Varie", "Otros", "Різне", "Разное", "Diversos", "Diğer"},
        }};

        enum class Look
        {
            Rows,     // label and value on one line
            Bars,     // two columns of labels with a bar below them
            Measures, // one line with a bar between the label and the value
        };

        struct Block
        {
            std::string title; // may be empty
            std::vector<Line> lines;
            Look look = Look::Rows;
        };

        struct State
        {
            int section = 0;
            tabs::Scroller scroller;
            std::array<std::vector<Block>, kSections.size()> pages;
            std::string progress; // "38.53%"
            float progressShare = 0.0f;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        // --- Contents -----------------------------------------------------------------------------------

        // Takes the lines with these numbers out of a list, in the order of the numbers.
        std::vector<Line> Take(std::vector<Line>& lines, std::span<const int> ids)
        {
            std::vector<Line> taken;
            for (const int id : ids)
            {
                const auto found = std::ranges::find(lines, id, &Line::id);
                if (found != lines.end())
                {
                    taken.push_back(std::move(*found));
                    lines.erase(found);
                }
            }
            return taken;
        }

        std::vector<Line> TakeRange(std::vector<Line>& lines, int first, int last)
        {
            std::vector<Line> taken;
            std::erase_if(lines, [&](Line& line)
            {
                const bool belongs = line.id >= first && line.id <= last;
                if (belongs)
                {
                    taken.push_back(line);
                }
                return belongs;
            });
            return taken;
        }

        void Add(std::vector<Block>& page, const Text& title, std::vector<Line> lines, Look look = Look::Rows)
        {
            if (!lines.empty())
            {
                page.push_back({localization::Capitals(Tr(title)), std::move(lines), look});
            }
        }

        constexpr Text kNoTitle{"", "", "", "", "", "", "", "", ""};

        std::vector<Block> PlayerPage(std::vector<Line> lines)
        {
            static constexpr Text kBody{"Body", "Corps", "Körper", "Fisico", "Cuerpo", "Тіло", "Тело", "Corpo",
                                        "Vücut"};
            static constexpr Text kSkills{"Skills", "Compétences", "Fähigkeiten", "Abilità", "Habilidades", "Навички",
                                          "Навыки", "Habilidades", "Beceriler"};
            static constexpr Text kLife{"Life", "Vie", "Leben", "Vita", "Vida", "Життя", "Жизнь", "Vida", "Yaşam"};
            constexpr std::array kBodyIds{64, 22, 23, 21, 225, 25}; // respect, stamina, muscle, fat, lungs, sex appeal
            constexpr std::array kSkillIds{160, 223, 229, 230, 81}; // driving, flying, bikes, bicycles, gambling
            std::vector<Block> page;
            Add(page, kBody, Take(lines, kBodyIds), Look::Bars);
            Add(page, kSkills, Take(lines, kSkillIds), Look::Bars);
            Add(page, kLife, std::move(lines));
            return page;
        }

        std::vector<Block> WeaponsPage(std::vector<Line> lines)
        {
            static constexpr Text kSkills{"Weapon Skills", "Maîtrise des armes", "Waffenfertigkeit", "Abilità con le armi",
                                          "Habilidad con armas", "Володіння зброєю", "Владение оружием",
                                          "Habilidade com armas", "Silah Becerileri"};
            static constexpr Text kShooting{"Shooting", "Tir", "Schießen", "Tiro", "Disparos", "Стрільба", "Стрельба",
                                            "Tiros", "Atış"};
            std::vector<Block> page;
            std::erase_if(lines, [](const Line& line) { return line.value.empty(); }); // the game's own heading
            Add(page, kSkills, TakeRange(lines, stats::kFirstWeaponSkill, stats::kLastWeaponSkill), Look::Bars);
            Add(page, kShooting, std::move(lines));
            return page;
        }

        std::vector<Block> MissionsPage(std::vector<Line> lines)
        {
            static constexpr Text kRaces{"Races", "Courses", "Rennen", "Gare", "Carreras", "Перегони", "Гонки",
                                         "Corridas", "Yarışlar"};
            std::vector<Block> page;
            std::vector<Line> races = TakeRange(lines, stats::kFirstRace, stats::kLastRace);
            Add(page, kNoTitle, std::move(lines));
            Add(page, kRaces, std::move(races));
            return page;
        }

        constexpr std::array kCollections{stats::kTags, stats::kSnapshots, stats::kHorseshoes, stats::kOysters,
                                          stats::kUniqueJumps};
        constexpr Text kCollectibles{"Collectibles", "Objets à collecter", "Sammelobjekte", "Oggetti da collezione",
                                     "Coleccionables", "Колекції", "Коллекции", "Colecionáveis", "Koleksiyonlar"};

        std::vector<Block> AchievementsPage(std::vector<Line> lines)
        {
            std::vector<Block> page;
            Add(page, kCollectibles, Take(lines, kCollections), Look::Measures);
            Add(page, kNoTitle, std::move(lines));
            return page;
        }

        std::vector<Block> OverviewPage(std::vector<Line> achievements, std::vector<Line> missions, std::vector<Line> misc)
        {
            constexpr std::array kPassed{stats::kMissionsPassed};
            constexpr std::array kTime{stats::kPlayingTime, stats::kDaysPassed};
            std::vector<Line> lines = Take(missions, kPassed);
            std::ranges::move(Take(misc, kTime), std::back_inserter(lines));
            std::vector<Block> page;
            Add(page, kNoTitle, std::move(lines));
            Add(page, kCollectibles, Take(achievements, kCollections), Look::Measures);
            return page;
        }

        void ReadProgress(const std::vector<Line>& misc)
        {
            State& state = Current();
            state.progress.clear();
            state.progressShare = 0.0f;
            const auto found = std::ranges::find(misc, stats::kProgress, &Line::id);
            if (found == misc.end())
            {
                return;
            }
            state.progress = found->value; // "38.53%"
            float percent = 0.0f;
            std::from_chars(state.progress.data(), state.progress.data() + state.progress.size(), percent);
            state.progressShare = std::clamp(percent / 100.0f, 0.0f, 1.0f);
        }

        void ShowSection(int section)
        {
            State& state = Current();
            state.section = section;
            state.scroller.ToTop();
        }

        // --- Drawing ------------------------------------------------------------------------------------

        // Goes through the page from top to bottom: the first time to find out how long it is, then to draw it.
        struct Flow
        {
            Painter& painter;
            const Rect& area;
            const tabs::Scroller* scroller; // nullptr while it only measures
            float y = 0.0f;

            // Takes the next `height` of the page. Returns how visible it is; 0 means that nothing has to be drawn.
            float Next(float height, Rect& box)
            {
                const float top = scroller ? y - scroller->Offset() : y;
                box = {area.left, area.top + top, area.right, area.top + top + height};
                y += height;
                return scroller ? scroller->Visibility(top, top + height) : 0.0f;
            }
        };

        TextStyle LabelStyle(float opacity)
        {
            return {fonts::Heading(), kLabelSize, kWhite.Faded(opacity), 0.026f};
        }

        TextStyle ValueStyle(float opacity)
        {
            return {fonts::HeadingBold(), kLabelSize, kWhite.Faded(opacity), 0.02f};
        }

        // A label that is too long for its place gets smaller rather than run into the value.
        void DrawLabel(Painter& painter, const Rect& box, std::string_view text, float opacity)
        {
            const std::string label = localization::Capitals(text);
            painter.DrawStringInRect(box, label, widgets::Fitting(painter, label, LabelStyle(opacity), box.Width()),
                                     TextAlign::Left);
        }

        void DrawMeasure(Painter& painter, const Rect& bar, float share, Color fill, float opacity)
        {
            painter.FillRect(bar, kGroove.Faded(opacity));
            if (share > 0.0f)
            {
                painter.FillRect({bar.left, bar.top, bar.left + bar.Width() * share, bar.bottom}, fill.Faded(opacity));
            }
        }

        void DrawRow(Flow& flow, const Line& line, Look look)
        {
            Rect row{};
            const float opacity = flow.Next(kRowHeight, row);
            if (opacity == 0.0f)
            {
                return;
            }
            Painter& painter = flow.painter;
            const float valueWidth = std::max(kMeasureValueWidth, painter.MeasureString(line.value, ValueStyle(1.0f)));
            painter.DrawStringInRect(row, line.value, ValueStyle(opacity), TextAlign::Right);
            float right = row.right - valueWidth - 20.0f;
            if (look == Look::Measures && line.share)
            {
                const float centerY = (row.top + row.bottom) * 0.5f;
                const float width = std::min(kMeasureWidth, row.Width() * 0.3f);
                DrawMeasure(painter, {right - width, centerY - kBarHeight * 0.5f, right, centerY + kBarHeight * 0.5f},
                            *line.share, kFill, opacity);
                right -= width + 20.0f;
            }
            DrawLabel(painter, {row.left, row.top, right, row.bottom}, line.label, opacity);
            painter.FillRect({row.left, row.bottom - 2.0f, row.right, row.bottom}, kWhite.WithAlpha(51).Faded(opacity));
        }

        void DrawBars(Flow& flow, std::span<const Line> lines)
        {
            const std::size_t perColumn = (lines.size() + 1) / 2;
            const float width = (flow.area.Width() - kColumnGap) * 0.5f;
            for (std::size_t i = 0; i < perColumn; ++i)
            {
                Rect row{};
                const float opacity = flow.Next(kBarPitch, row);
                if (opacity == 0.0f)
                {
                    continue;
                }
                for (std::size_t column = 0; column < 2; ++column)
                {
                    const std::size_t index = column * perColumn + i;
                    if (index >= lines.size())
                    {
                        break;
                    }
                    const Line& line = lines[index];
                    const float left = row.left + static_cast<float>(column) * (width + kColumnGap);
                    const Rect text{left, row.top, left + width, row.top + 40.0f};
                    Painter& painter = flow.painter;
                    const float valueWidth = painter.MeasureString(line.value, ValueStyle(1.0f));
                    painter.DrawStringInRect(text, line.value, ValueStyle(opacity), TextAlign::Right);
                    DrawLabel(painter, {text.left, text.top, text.right - valueWidth - 16.0f, text.bottom}, line.label, opacity);
                    DrawMeasure(painter, Rect::FromSize(left, text.bottom + 2.0f, width, kBarHeight),
                                line.share.value_or(0.0f), kFill, opacity);
                }
            }
        }

        void DrawHeading(Flow& flow, std::string_view title)
        {
            Rect box{};
            if (const float opacity = flow.Next(kHeadingHeight, box); opacity > 0.0f)
            {
                flow.painter.DrawStringInRect({box.left, box.top, box.right, box.top + 40.0f}, title,
                                              {fonts::HeadingBold(), kHeadingSize, kWhite.Faded(opacity), 0.015f},
                                              TextAlign::Left);
            }
        }

        // The big number at the top of the overview.
        void DrawProgress(Flow& flow)
        {
            static constexpr Text kTitle{"TOTAL PROGRESS", "PROGRESSION TOTALE", "GESAMTFORTSCHRITT", "PROGRESSO TOTALE",
                                         "PROGRESO TOTAL", "ЗАГАЛЬНИЙ ПРОГРЕС", "ОБЩИЙ ПРОГРЕСС", "PROGRESSO TOTAL",
                                         "TOPLAM İLERLEME"};
            DrawHeading(flow, Tr(kTitle));
            Rect box{};
            if (const float opacity = flow.Next(kProgressHeight, box); opacity > 0.0f)
            {
                const State& state = Current();
                const TextStyle style{fonts::HeadingBold(), 128.0f, kWhite.Faded(opacity), 0.0f};
                flow.painter.DrawStringInRect({box.left, box.top, box.right, box.top + 92.0f}, state.progress, style,
                                              TextAlign::Left);
                const float left = box.left + flow.painter.MeasureString(state.progress, style) + 32.0f;
                DrawMeasure(flow.painter, {left, box.top + 70.0f, box.right, box.top + 88.0f}, state.progressShare,
                            widgets::kGold, opacity);
            }
        }

        void DrawPage(Flow& flow)
        {
            const State& state = Current();
            if (state.section == 0 && !state.progress.empty())
            {
                DrawProgress(flow);
            }
            const std::vector<Block>& page = state.pages[static_cast<std::size_t>(state.section)];
            for (const Block& block : page)
            {
                if (&block != &page.front())
                {
                    flow.y += kBlockGap;
                }
                if (!block.title.empty())
                {
                    DrawHeading(flow, block.title);
                }
                if (block.look == Look::Bars)
                {
                    DrawBars(flow, block.lines);
                    continue;
                }
                for (const Line& line : block.lines)
                {
                    DrawRow(flow, line, block.look);
                }
            }
        }
    }

    void Open()
    {
        State& state = Current();
        std::vector<Line> achievements = stats::Read(Section::Achievements);
        std::vector<Line> missions = stats::Read(Section::Missions);
        std::vector<Line> misc = stats::Read(Section::Misc);
        ReadProgress(misc);
        const auto plain = [](std::vector<Line> lines)
        {
            std::vector<Block> page;
            Add(page, kNoTitle, std::move(lines));
            return page;
        };
        state.pages[0] = OverviewPage(achievements, missions, misc);
        state.pages[1] = PlayerPage(stats::Read(Section::Player));
        state.pages[2] = plain(stats::Read(Section::Money));
        state.pages[3] = WeaponsPage(stats::Read(Section::Weapons));
        state.pages[4] = plain(stats::Read(Section::Crimes));
        state.pages[5] = plain(stats::Read(Section::Gangs));
        state.pages[6] = AchievementsPage(std::move(achievements));
        state.pages[7] = MissionsPage(std::move(missions));
        state.pages[8] = plain(std::move(misc));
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
        Flow measure{painter, area, nullptr};
        DrawPage(measure);
        state.scroller.Update(measure.y, area.Height());
        Flow draw{painter, area, &state.scroller};
        DrawPage(draw);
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
