#include "games/sa/map/MapIndex.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <utility>

#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/Localization.h"
#include "games/sa/Widgets.h"
#include "games/sa/map/MapIcons.h"

namespace parallax::sa
{
    namespace
    {
        using blips::Blip;
        using blips::Section;
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using render::Vec2;

        struct Heading
        {
            Section section;
            int sign;
            Text name;
        };

        // From the top of the column to its bottom.
        constexpr std::array kHeadings{
            Heading{Section::Personal, map_icons::kArrow, {"PERSONAL", "PERSONNEL", "PERSÖNLICH", "PERSONALE", "PERSONAL",
                                                           "ОСОБИСТЕ", "ЛИЧНОЕ", "PESSOAL", "KİŞİSEL"}},
            Heading{Section::Missions, map_icons::kBook, {"MISSIONS", "MISSIONS", "MISSIONEN", "MISSIONI", "MISIONES",
                                                          "МІСІЇ", "МИССИИ", "MISSÕES", "GÖREVLER"}},
            Heading{Section::Activities, 54, {"ACTIVITIES", "ACTIVITÉS", "AKTIVITÄTEN", "ATTIVITÀ", "ACTIVIDADES",
                                              "РОЗВАГИ", "РАЗВЛЕЧЕНИЯ", "ATIVIDADES", "ETKİNLİKLER"}},
            Heading{Section::Vehicles, map_icons::kCar, {"VEHICLES", "VÉHICULES", "FAHRZEUGE", "VEICOLI", "VEHÍCULOS",
                                                         "ТРАНСПОРТ", "ТРАНСПОРТ", "VEÍCULOS", "ARAÇLAR"}},
            Heading{Section::AmmuNation, 6, localization::Same("AMMU-NATION")},
            Heading{Section::Style, 45, {"STYLE", "STYLE", "STIL", "STILE", "ESTILO", "СТИЛЬ", "СТИЛЬ", "ESTILO",
                                         "TARZ"}},
            Heading{Section::Food, 50,
                    {"FOOD & DRINK", "MANGER ET BOIRE", "ESSEN & TRINKEN", "CIBO E BEVANDE", "COMIDA Y BEBIDA",
                     "ЇЖА ТА НАПОЇ", "ЕДА И НАПИТКИ", "COMIDA E BEBIDA", "YİYECEK VE İÇECEK"}},
            Heading{Section::Services, 22, {"SERVICES", "SERVICES", "DIENSTE", "SERVIZI", "SERVICIOS", "ПОСЛУГИ",
                                            "УСЛУГИ", "SERVIÇOS", "HİZMETLER"}},
        };
        static_assert(kHeadings.size() == static_cast<std::size_t>(Section::Count));

        const Heading& HeadingOf(Section section)
        {
            return *std::ranges::find(kHeadings, section, &Heading::section);
        }

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kPanel = widgets::kInk;
        constexpr Color kGold = Color::FromHex(0xF2C744);

        constexpr float kOpenSeconds = 0.14f;

        // Layout in virtual units (1920x1080 reference), after GTA 6's proportions.
        constexpr Rect kColumn{19.0f, 120.0f, 93.0f, 0.0f}; // its bottom depends on the number of icons
        constexpr float kIconTop = 131.0f;
        constexpr float kIconPitch = 56.0f;
        constexpr float kIconBox = 48.0f;

        constexpr float kTitleCenter = 64.0f;
        constexpr float kListLeft = 101.0f;
        constexpr float kListRight = 511.0f;
        constexpr float kKindsTop = 131.0f;
        constexpr float kPlacesTop = 186.0f; // below the name of their kind
        constexpr float kRowHeight = 62.0f;
        constexpr float kListBottom = 84.0f; // from the bottom of the screen
        constexpr float kRowIcon = 31.0f;

        // A text that is too long ends in dots.
        std::string Shorten(const Painter& painter, std::string_view text, const TextStyle& style, float width)
        {
            std::string shorter(text);
            while (!shorter.empty() && painter.MeasureString(shorter, style) > width)
            {
                shorter = shorter.substr(0, shorter.ends_with("…") ? shorter.size() - 3 : shorter.size());
                // A letter outside of ASCII has several bytes, and all but the first look like 10xxxxxx.
                while (!shorter.empty() && (static_cast<unsigned char>(shorter.back()) & 0xC0) == 0x80)
                {
                    shorter.pop_back();
                }
                if (!shorter.empty())
                {
                    shorter.pop_back();
                }
                shorter += "…";
            }
            return shorter;
        }

        bool SameKind(const Blip& a, const Blip& b)
        {
            return a.sprite == b.sprite && a.picture == b.picture && a.name == b.name;
        }

        bool Contains(const Rect& rect, Vec2 point)
        {
            return point.x >= rect.left && point.x < rect.right && point.y >= rect.top && point.y < rect.bottom;
        }
    }

    void MapIndex::Fill(std::span<const Blip> blips, const Districts& districts, float playerX, float playerY)
    {
        chapters_.clear();
        for (const Heading& heading : kHeadings)
        {
            Chapter chapter{heading.section, {}};
            for (const Blip& blip : blips)
            {
                if (blip.section != heading.section || blip.IsSmall())
                {
                    continue;
                }
                auto kind = std::ranges::find_if(chapter.kinds, [&](const Kind& known)
                                                 { return SameKind(*known.places.front().blip, blip); });
                if (kind == chapter.kinds.end())
                {
                    kind = chapter.kinds.insert(chapter.kinds.end(), Kind{});
                }
                kind->places.push_back({&blip, districts.NameAt(blip.x, blip.y)});
            }
            if (chapter.kinds.empty())
            {
                continue;
            }
            // Kinds always have the same order, so the player learns where they are.
            std::ranges::stable_sort(chapter.kinds, {}, [](const Kind& kind)
                                     {
                                         const Blip& blip = *kind.places.front().blip;
                                         return std::pair(blip.picture != nullptr, blip.sprite); // those of scripts last
                                     });
            for (Kind& kind : chapter.kinds)
            {
                std::ranges::sort(kind.places, {}, [&](const Entry& entry)
                                  { return std::hypot(entry.blip->x - playerX, entry.blip->y - playerY); });
            }
            chapters_.push_back(std::move(chapter));
        }

        level_ = Level::Closed;
        opened_ = 0.0f;
        mouse_.reset();
        const auto last = std::ranges::find(chapters_, lastSection_, &Chapter::section);
        chapter_ = last != chapters_.end() ? static_cast<std::size_t>(last - chapters_.begin()) : 0;
        kind_ = place_ = first_ = 0;
    }

    const MapIndex::Chapter* MapIndex::Current() const
    {
        return chapter_ < chapters_.size() ? &chapters_[chapter_] : nullptr;
    }

    const MapIndex::Kind* MapIndex::CurrentKind() const
    {
        const Chapter* chapter = Current();
        return chapter && kind_ < chapter->kinds.size() ? &chapter->kinds[kind_] : nullptr;
    }

    bool MapIndex::Shows(const Blip& blip) const
    {
        const Chapter* chapter = Current();
        if (!IsOpen() || !chapter)
        {
            return true;
        }
        if (blip.section != chapter->section)
        {
            return false;
        }
        // One contact among others needs the others for comparison; one kind of shops doesn't.
        const Kind* kind = level_ == Level::Sections ? nullptr : CurrentKind();
        return !kind || kind->places.size() == 1 || SameKind(blip, *kind->places.front().blip);
    }

    const Blip* MapIndex::Place() const
    {
        const Kind* kind = CurrentKind();
        if (!kind)
        {
            return nullptr;
        }
        if (level_ == Level::Places)
        {
            return kind->places[place_].blip;
        }
        return level_ == Level::Kinds && kind->places.size() == 1 ? kind->places.front().blip : nullptr;
    }

    // --- Moving through the lists -------------------------------------------------------------------

    std::size_t MapIndex::RowCount() const
    {
        if (level_ == Level::Places)
        {
            const Kind* kind = CurrentKind();
            return kind ? kind->places.size() : 0;
        }
        const Chapter* chapter = Current();
        return chapter ? chapter->kinds.size() : 0;
    }

    MapIndex::Row MapIndex::GetRow(std::size_t index) const
    {
        if (level_ == Level::Places)
        {
            const Entry& entry = CurrentKind()->places[index];
            return {entry.blip, entry.district, false};
        }
        const Kind& kind = Current()->kinds[index];
        const Blip* blip = kind.places.front().blip;
        return {blip, blip->name, kind.places.size() > 1};
    }

    std::size_t& MapIndex::Highlighted()
    {
        return level_ == Level::Sections ? chapter_ : level_ == Level::Places ? place_ : kind_;
    }

    void MapIndex::KeepVisible()
    {
        const std::size_t row = level_ == Level::Places ? place_ : kind_;
        const std::size_t visible = VisibleRows();
        first_ = std::clamp(first_, row >= visible ? row - visible + 1 : 0, row);
    }

    bool MapIndex::Open()
    {
        if (IsOpen() || chapters_.empty())
        {
            return false;
        }
        level_ = Level::Sections;
        kind_ = place_ = first_ = 0;
        return true;
    }

    bool MapIndex::Move(int step)
    {
        const int count = static_cast<int>(level_ == Level::Sections ? chapters_.size() : RowCount());
        if (!IsOpen() || count < 2)
        {
            return false;
        }
        std::size_t& row = Highlighted();
        row = static_cast<std::size_t>(((static_cast<int>(row) + step) % count + count) % count);
        if (level_ == Level::Sections)
        {
            kind_ = 0;
            lastSection_ = Current()->section;
        }
        KeepVisible();
        return true;
    }

    bool MapIndex::Enter()
    {
        const Kind* kind = CurrentKind();
        if (level_ == Level::Sections && kind)
        {
            level_ = Level::Kinds;
        }
        else if (level_ == Level::Kinds && kind && kind->places.size() > 1)
        {
            level_ = Level::Places;
            place_ = 0;
        }
        else
        {
            return false;
        }
        first_ = 0;
        return true;
    }

    bool MapIndex::Back()
    {
        switch (level_)
        {
        case Level::Closed:
            return false;
        case Level::Sections:
            level_ = Level::Closed;
            break;
        case Level::Kinds:
            level_ = Level::Sections;
            kind_ = 0;
            break;
        case Level::Places:
            level_ = Level::Kinds;
            break;
        }
        KeepVisible();
        return true;
    }

    // --- The mouse ----------------------------------------------------------------------------------

    Rect MapIndex::IconArea(std::size_t chapter) const
    {
        const float middle = (kColumn.left + kColumn.right) * 0.5f;
        return Rect::FromSize(middle - kIconBox * 0.5f, kIconTop + static_cast<float>(chapter) * kIconPitch, kIconBox,
                              kIconBox);
    }

    Rect MapIndex::RowArea(std::size_t row) const
    {
        const float top = level_ == Level::Places ? kPlacesTop : kKindsTop;
        return Rect::FromSize(kListLeft, top + static_cast<float>(row - first_) * kRowHeight, kListRight - kListLeft,
                              kRowHeight);
    }

    std::size_t MapIndex::VisibleRows() const
    {
        const float top = level_ == Level::Places ? kPlacesTop : kKindsTop;
        return static_cast<std::size_t>(std::max(1.0f, (canvasHeight_ - kListBottom - top) / kRowHeight));
    }

    Rect MapIndex::Area() const
    {
        if (IsOpen())
        {
            return {0.0f, 0.0f, kPanelWidth, canvasHeight_};
        }
        if (chapters_.empty())
        {
            return {};
        }
        // As much space below the last icon as above the first one.
        const float bottom = IconArea(chapters_.size() - 1).bottom + kIconTop - kColumn.top;
        return {kColumn.left, kColumn.top, kColumn.right, bottom};
    }

    bool MapIndex::Covers(Vec2 point) const
    {
        return Contains(Area(), point);
    }

    void MapIndex::Point(std::optional<Vec2> mouse)
    {
        mouse_ = mouse;
    }

    MapIndex::Click MapIndex::ClickAt(Vec2 point)
    {
        for (std::size_t i = 0; i < chapters_.size(); ++i)
        {
            if (!Contains(IconArea(i), point))
            {
                continue;
            }
            // The icon of the open section closes it.
            const bool closes = IsOpen() && i == chapter_;
            level_ = closes ? Level::Closed : Level::Kinds;
            chapter_ = i;
            lastSection_ = chapters_[i].section;
            kind_ = first_ = 0;
            return Click::Changed;
        }
        if (!IsOpen())
        {
            return Click::Nothing;
        }
        if (level_ == Level::Places && point.y > kKindsTop && point.y < kPlacesTop)
        {
            Back(); // a click on the name of the list
            return Click::Changed;
        }
        const std::size_t end = std::min(RowCount(), first_ + VisibleRows());
        for (std::size_t row = first_; row < end; ++row)
        {
            if (!Contains(RowArea(row), point))
            {
                continue;
            }
            if (level_ == Level::Sections)
            {
                level_ = Level::Kinds;
                kind_ = row;
            }
            else if (Highlighted() == row && Place())
            {
                return Click::Chosen;
            }
            Highlighted() = row;
            Enter();
            return Click::Changed;
        }
        return Click::Nothing;
    }

    void MapIndex::Scroll(int rows)
    {
        const std::size_t count = RowCount();
        const std::size_t last = count > VisibleRows() ? count - VisibleRows() : 0;
        first_ = static_cast<std::size_t>(std::clamp(static_cast<int>(first_) + rows, 0, static_cast<int>(last)));
    }

    // --- Drawing ------------------------------------------------------------------------------------

    void MapIndex::Draw(Painter& painter, float seconds)
    {
        const float step = seconds / kOpenSeconds;
        opened_ = std::clamp(opened_ + (IsOpen() ? step : -step), 0.0f, 1.0f);
        canvasHeight_ = painter.GetCanvas().Height();
        if (chapters_.empty())
        {
            return;
        }
        if (opened_ > 0.0f)
        {
            DrawLists(painter);
        }
        DrawColumn(painter);
    }

    void MapIndex::DrawColumn(Painter& painter) const
    {
        if (!IsOpen())
        {
            painter.FillRect(Area(), kPanel.WithAlpha(228).Faded(1.0f - opened_));
        }
        for (std::size_t i = 0; i < chapters_.size(); ++i)
        {
            const Rect box = IconArea(i);
            const bool current = IsOpen() && i == chapter_;
            const bool marked = current && level_ == Level::Sections;
            if (marked)
            {
                // White, and a little darker towards a corner.
                constexpr Color kShade = Color::FromHex(0x9BA29D);
                painter.FillRect(box, kWhite, Mix(kWhite, kShade, 0.45f), kShade, Mix(kWhite, kShade, 0.45f));
            }
            else if (current || (mouse_ && Contains(box, *mouse_)))
            {
                painter.FillRect(box, kWhite.WithAlpha(current ? 84 : 44));
            }
            if (current)
            {
                painter.FillRect({box.left - 11.0f, box.top, box.left - 6.0f, box.bottom}, kGold);
            }
            map_icons::DrawSign(painter, {(box.left + box.right) * 0.5f, (box.top + box.bottom) * 0.5f},
                                HeadingOf(chapters_[i].section).sign, 1.16f, marked ? kPanel : kWhite.WithAlpha(238));
        }
    }

    void MapIndex::DrawLists(Painter& painter) const
    {
        const float height = painter.GetCanvas().Height();
        painter.FillRect({0.0f, 0.0f, kPanelWidth, height}, kPanel.WithAlpha(236).Faded(opened_));

        const Heading& heading = HeadingOf(Current()->section);
        const TextStyle title{fonts::HeadingBold(), 48.0f, kWhite.Faded(opened_), 0.02f};
        painter.DrawStringInRect({33.0f, kTitleCenter - 30.0f, kPanelWidth, kTitleCenter + 30.0f}, Tr(heading.name), title,
                                 TextAlign::Left);
        if (level_ == Level::Places)
        {
            const float middle = (kKindsTop + kPlacesTop) * 0.5f;
            const TextStyle name{fonts::HeadingBold(), 34.0f, kWhite.Faded(opened_), 0.02f};
            map_icons::DrawSign(painter, {kListLeft + 9.0f, middle}, map_icons::kBackChevron, 0.95f, kWhite.Faded(opened_));
            painter.DrawStringInRect({kListLeft + 27.0f, middle - 24.0f, kListRight, middle + 24.0f},
                                     localization::Capitals(CurrentKind()->places.front().blip->name), name, TextAlign::Left);
        }

        const std::size_t count = RowCount();
        const std::size_t end = std::min(count, first_ + VisibleRows());
        const std::size_t highlighted = level_ == Level::Places ? place_ : kind_;
        for (std::size_t i = first_; i < end; ++i)
        {
            const Row row = GetRow(i);
            const Rect area = RowArea(i);
            const float middle = (area.top + area.bottom) * 0.5f;
            const bool marked = (level_ == Level::Kinds || level_ == Level::Places) && i == highlighted;
            if (marked)
            {
                widgets::DrawHighlight(painter, area.Inset(3.0f), 0.4f, opened_);
            }
            else
            {
                if (mouse_ && Contains(area, *mouse_))
                {
                    painter.FillRect(area.Inset(3.0f), kWhite.WithAlpha(26).Faded(opened_));
                }
                if (i + 1 < count)
                {
                    widgets::DrawLine(painter, area.left, area.right, area.bottom, opened_ * 0.6f);
                }
            }

            const Rect icon = Rect::FromSize(area.left + 15.0f, middle - kRowIcon * 0.5f, kRowIcon, kRowIcon);
            painter.FillRoundedRect(icon.Inset(-1.5f), 8.0f, render::colors::kBlack.Faded(opened_));
            painter.FillRoundedRect(icon, 6.5f, row.blip->color.Faded(opened_));
            const Vec2 center{(icon.left + icon.right) * 0.5f, middle};
            if (row.blip->picture)
            {
                map_icons::DrawPicture(painter, center, row.blip->picture, 0.96f, opened_);
            }
            else
            {
                map_icons::DrawSign(painter, center, row.blip->sprite, 0.96f, kPanel.Faded(opened_));
            }

            const Color ink = (marked ? kPanel : kWhite).Faded(opened_);
            const TextStyle label{fonts::TextMedium(), 27.0f, ink, 0.0f};
            const float left = icon.right + 14.0f;
            const float right = area.right - (row.leadsOn ? 46.0f : 14.0f);
            painter.DrawStringInRect({left, area.top, right, area.bottom}, Shorten(painter, row.label, label, right - left),
                                     label, TextAlign::Left);
            if (row.leadsOn)
            {
                map_icons::DrawSign(painter, {area.right - 24.0f, middle}, map_icons::kChevron, 0.72f,
                                    kWhite.Faded(opened_));
            }
        }

        // Where the player is in a long list.
        const TextStyle counter{fonts::Text(), 26.0f, kWhite.WithAlpha(190).Faded(opened_), 0.0f};
        const Rect bottom{33.0f, height - 66.0f, kPanelWidth, height - 26.0f};
        if (level_ == Level::Places)
        {
            painter.DrawStringInRect(bottom, std::format("{} / {}", place_ + 1, count), counter, TextAlign::Left);
        }
        if (count > VisibleRows())
        {
            const float top = RowArea(first_).top;
            const float length = static_cast<float>(VisibleRows()) * kRowHeight;
            const float part = length / static_cast<float>(count);
            const auto bar = [&](float from, float to, int alpha)
            {
                painter.FillRoundedRect({kListRight + 10.0f, top + from, kListRight + 15.0f, top + to}, 2.5f,
                                        kWhite.WithAlpha(static_cast<std::uint8_t>(alpha)).Faded(opened_));
            };
            bar(0.0f, length, 36);
            bar(static_cast<float>(first_) * part, static_cast<float>(first_ + VisibleRows()) * part, 170);
        }
    }
}
