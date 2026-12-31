#include "games/sa/CjPage.h"

// For the VK_ codes. The min and max macros of <windows.h> would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <plugin.h>
#include <CPlayerPed.h>
#include <CStats.h>
#include <common.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "core/Gamepad.h"
#include "core/Input.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/Localization.h"
#include "games/sa/PlayerModel.h"
#include "games/sa/Stats.h"
#include "games/sa/Tabs.h"
#include "games/sa/WeaponNames.h"
#include "games/sa/map/GameInfo.h"

namespace parallax::sa::cj_page
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using gamepad::Button;
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using stats::Line;
        using widgets::kMargin;
        using widgets::Prompt;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kGroove = widgets::kInk.WithAlpha(128);
        constexpr Color kFill = Color::FromHex(0xA6DB72);

        // Layout in virtual units (1920x1080 reference).
        constexpr float kListWidth = 694.0f;
        constexpr float kListTop = 194.0f;
        constexpr float kTitleHeight = 66.0f;
        constexpr float kLabelSize = 31.0f;
        constexpr float kLabelHeight = 40.0f;
        constexpr float kBarPitch = 69.0f;
        constexpr float kBarHeight = 10.0f;
        constexpr float kRowsTop = 20.0f; // below the last bar
        constexpr float kRowHeight = 58.0f;
        // Where CJ stands: from below the bar with the tabs down to the prompts.
        constexpr float kModelTop = 168.0f;
        constexpr float kModelBottom = 60.0f; // from the bottom of the screen
        constexpr float kModelCenter = 570.0f;

        struct State
        {
            std::vector<Line> bars;
            std::vector<Line> rows;
            Clock::time_point updatedAt;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        // --- Contents -----------------------------------------------------------------------------------

        std::vector<Line> ReadBars()
        {
            constexpr std::array kIds{stats::kRespect, stats::kStamina, stats::kMuscle, stats::kFat, stats::kSexAppeal};
            const std::vector<Line> all = stats::Read(stats::Section::Player);
            std::vector<Line> bars;
            for (const int id : kIds)
            {
                const auto found = std::ranges::find(all, id, &Line::id);
                if (found != all.end())
                {
                    bars.push_back(*found);
                }
            }
            return bars;
        }

        // "AK-47, Gangster". Only guns have such a level.
        std::string WeaponInHand(const CPlayerPed& player)
        {
            constexpr int kFirstGun = 22; // eWeaponType: the pistol
            constexpr int kLastGun = 31;
            constexpr int kTec9 = 32; // counts as a machine pistol, like the Micro Uzi
            constexpr int kMicroUzi = 28;
            const int type = static_cast<int>(player.m_aWeapons[player.m_nSelectedWepSlot].m_eWeaponType);
            std::string name(Tr(weapon_names::Of(type)));
            const int gun = type == kTec9 ? kMicroUzi : type;
            if (gun >= kFirstGun && gun <= kLastGun)
            {
                const std::vector<Line> weapons = stats::Read(stats::Section::Weapons);
                const auto skill = std::ranges::find(weapons, stats::kFirstWeaponSkill + gun - kFirstGun, &Line::id);
                if (skill != weapons.end() && !skill->value.empty())
                {
                    name += ", " + skill->value;
                }
            }
            return name;
        }

        std::vector<Line> ReadRows()
        {
            static constexpr Text kMoney{"Money", "Argent", "Geld", "Denaro", "Dinero", "Гроші", "Деньги", "Dinheiro",
                                         "Para"};
            static constexpr Text kArmor{"Armor", "Gilet pare-balles", "Schutzweste", "Giubbotto", "Chaleco", "Бронежилет", "Бронежилет",
                                         "Colete", "Zırh"};
            static constexpr Text kWeapon{"Current Weapon", "Arme actuelle", "Aktuelle Waffe", "Arma in uso", "Arma actual",
                                          "Зброя в руках", "Оружие в руках", "Arma atual", "Mevcut Silah"};
            static constexpr Text kTerritories{"Territories Held", "Territoires contrôlés", "Eigene Reviere",
                                               "Territori controllati", "Territorios controlados", "Території під контролем",
                                               "Территории под контролем", "Territórios dominados",
                                               "Kontrol Edilen Bölgeler"};
            static constexpr Text kGirlfriends{"Girlfriends", "Petites amies", "Freundinnen", "Fidanzate", "Novias", "Дівчата",
                                               "Девушки", "Namoradas", "Kız Arkadaşlar"};
            const auto number = [](int id) { return std::to_string(std::lround(CStats::GetStatValue(static_cast<unsigned short>(id)))); };
            const auto line = [](const Text& label, std::string value) { return Line{0, std::string(Tr(label)), std::move(value), {}}; };

            std::vector<Line> rows{line(kMoney, game_info::Money())};
            if (const CPlayerPed* player = FindPlayerPed())
            {
                rows.push_back(line(kArmor, std::to_string(std::lround(player->m_fArmour))));
                rows.push_back(line(kWeapon, WeaponInHand(*player)));
            }
            rows.push_back(line(kTerritories, number(stats::kTerritoriesHeld)));
            rows.push_back(line(kGirlfriends, number(stats::kGirlfriends)));
            return rows;
        }

        // --- Drawing ------------------------------------------------------------------------------------

        void DrawLabels(Painter& painter, const Rect& row, const Line& line)
        {
            const std::string value = localization::Capitals(line.value);
            const TextStyle valueStyle{fonts::HeadingBold(), kLabelSize, kWhite, 0.02f};
            painter.DrawStringInRect(row, value, valueStyle, TextAlign::Right);
            const std::string label = localization::Capitals(line.label);
            const TextStyle labelStyle{fonts::Heading(), kLabelSize, kWhite, 0.026f};
            const float room = row.Width() - painter.MeasureString(value, valueStyle) - 20.0f;
            painter.DrawStringInRect(row, label, widgets::Fitting(painter, label, labelStyle, room), TextAlign::Left);
        }

        Rect ModelArea(const render::Canvas& canvas)
        {
            // In the middle of the room that the list leaves, which is wider on a wide screen.
            constexpr float kReferenceRoom = render::Canvas::kReferenceWidth - kMargin - kListWidth;
            const float center = kModelCenter * (canvas.Width() - kMargin - kListWidth) / kReferenceRoom;
            return {center - 320.0f, kModelTop, center + 320.0f, canvas.Height() - kModelBottom};
        }
    }

    void Open()
    {
        State& state = Current();
        state.bars = ReadBars();
        state.rows = ReadRows();
        state.updatedAt = Clock::now();
        player_model::Create();
    }

    void Close()
    {
        player_model::Destroy();
    }

    void HandleInput()
    {
        constexpr float kTurnSpeed = 2.2f; // radians per second
        constexpr float kLongestFrame = 0.1f;
        State& state = Current();
        const Clock::time_point now = Clock::now();
        const float seconds = std::min(std::chrono::duration<float>(now - state.updatedAt).count(), kLongestFrame);
        state.updatedAt = now;
        const auto held = [](int letter, int arrow) { return input::IsDown(letter) || input::IsDown(arrow) ? 1.0f : 0.0f; };
        const float turn = held('X', VK_RIGHT) - held('Z', VK_LEFT) + gamepad::RightX();
        player_model::Turn(turn * kTurnSpeed * seconds);
    }

    void DrawModel()
    {
        static Clock::time_point drawnAt = Clock::now();
        const Clock::time_point now = Clock::now();
        const float seconds = std::chrono::duration<float>(now - drawnAt).count();
        drawnAt = now;
        const render::Canvas canvas(SCREEN_WIDTH, SCREEN_HEIGHT);
        player_model::Draw(canvas, ModelArea(canvas), seconds);
    }

    void Draw(Painter& painter)
    {
        static constexpr Text kName{localization::Same("CARL JOHNSON", "КАРЛ ДЖОНСОН", "КАРЛ ДЖОНСОН")};
        const State& state = Current();
        const float right = painter.GetCanvas().Width() - kMargin;
        const float left = right - kListWidth;
        float y = kListTop;
        painter.DrawStringInRect({left, y, right, y + 40.0f}, Tr(kName), {fonts::HeadingBold(), 40.0f, kWhite, 0.015f},
                                 TextAlign::Left);
        widgets::DrawUnderline(painter, left, right, y + 52.0f, 1.0f);
        y += kTitleHeight;
        for (const Line& line : state.bars)
        {
            DrawLabels(painter, {left, y, right, y + kLabelHeight}, line);
            const Rect bar = Rect::FromSize(left, y + kLabelHeight + 3.0f, kListWidth, kBarHeight);
            painter.FillRect(bar, kGroove);
            painter.FillRect({bar.left, bar.top, bar.left + bar.Width() * line.share.value_or(0.0f), bar.bottom}, kFill);
            y += kBarPitch;
        }
        y += kRowsTop;
        for (const Line& line : state.rows)
        {
            const Rect row{left, y, right, y + kRowHeight};
            DrawLabels(painter, row, line);
            painter.FillRect({left, row.bottom - 2.0f, right, row.bottom}, kWhite.WithAlpha(51));
            y += kRowHeight;
        }
    }

    std::span<const Prompt> Prompts()
    {
        static constexpr Text kTurn{"ROTATE", "PIVOTER", "DREHEN", "RUOTA", "GIRAR", "ОБЕРТАТИ", "ПОВОРАЧИВАТЬ", "GIRAR",
                                    "DÖNDÜR"};
        static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД", "VOLTAR",
                                    "GERİ"};
        static constexpr std::array<Prompt, 2> kPrompts{{{kTurn, "Z / X", Button::RightStick}, {kBack, "BACKSPACE", Button::B}}};
        const std::span<const Prompt> all = kPrompts;
        return player_model::Exists() ? all : all.subspan(1);
    }
}
