#include "core/bake/Pattern.h"

#include <stdexcept>
#include <string>
#include <utility>

namespace parallax::bake
{
    // Turns the text of a pattern into steps.
    class Pattern::Parser
    {
    public:
        explicit Parser(std::string_view source) : source_(source)
        {
        }

        std::vector<Step> Parse()
        {
            std::vector<Step> steps = Alternatives();
            if (at_ != source_.size())
            {
                Fail("a bracket too many");
            }
            steps.push_back({Kind::Done});
            return steps;
        }

    private:
        [[noreturn]] void Fail(const char* problem) const
        {
            throw std::invalid_argument(std::string("pattern: ") + problem);
        }

        bool Take(std::string_view text)
        {
            if (!source_.substr(at_).starts_with(text))
            {
                return false;
            }
            at_ += text.size();
            return true;
        }

        // The targets of steps count from the start of their own list, so they move when the list goes into another one.
        static void Append(std::vector<Step>& steps, std::vector<Step> more)
        {
            const auto offset = static_cast<std::uint32_t>(steps.size());
            for (Step& step : more)
            {
                step.target += offset;
            }
            steps.insert(steps.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
        }

        std::vector<Step> Alternatives()
        {
            std::vector<Step> first = Sequence();
            if (!Take("|"))
            {
                return first;
            }
            std::vector<Step> others = Alternatives();
            // Choice, first, Jump to the end, others
            std::vector<Step> steps;
            steps.push_back({.kind = Kind::Choice, .target = static_cast<std::uint32_t>(first.size() + 2)});
            Append(steps, std::move(first));
            steps.push_back({.kind = Kind::Jump, .target = static_cast<std::uint32_t>(steps.size() + 1 + others.size())});
            Append(steps, std::move(others));
            return steps;
        }

        std::vector<Step> Sequence()
        {
            std::vector<Step> steps;
            while (at_ < source_.size() && source_[at_] != '|' && source_[at_] != ')')
            {
                std::vector<Step> part = Part();
                if (Take("?"))
                {
                    steps.push_back({.kind = Kind::Choice,
                                     .target = static_cast<std::uint32_t>(steps.size() + 1 + part.size())});
                    Append(steps, std::move(part));
                }
                else if (Take("*"))
                {
                    const auto start = static_cast<std::uint32_t>(steps.size());
                    steps.push_back({.kind = Kind::Choice, .target = static_cast<std::uint32_t>(start + 2 + part.size())});
                    Append(steps, std::move(part));
                    steps.push_back({.kind = Kind::Jump, .target = start});
                }
                else
                {
                    Append(steps, std::move(part));
                }
            }
            return steps;
        }

        std::vector<Step> Part()
        {
            if (Take("("))
            {
                Step look{.kind = Kind::Look};
                bool isLook = true;
                if (Take("?<!"))
                {
                    look.behind = look.negative = true;
                }
                else if (Take("?<="))
                {
                    look.behind = true;
                }
                else if (Take("?!"))
                {
                    look.negative = true;
                }
                else if (!Take("?="))
                {
                    isLook = false;
                }
                std::vector<Step> inside = Alternatives();
                if (!Take(")"))
                {
                    Fail("a bracket is not closed");
                }
                if (!isLook)
                {
                    return inside;
                }
                std::vector<Step> steps;
                look.target = static_cast<std::uint32_t>(inside.size() + 2);
                steps.push_back(look);
                Append(steps, std::move(inside));
                steps.push_back({Kind::Done});
                return steps;
            }
            if (Take("^"))
            {
                return {Step{Kind::Start}};
            }
            if (Take("$"))
            {
                return {Step{Kind::End}};
            }

            Step step{.kind = Kind::Character};
            if (Take("["))
            {
                while (!Take("]"))
                {
                    if (at_ >= source_.size())
                    {
                        Fail("a set is not closed");
                    }
                    step.set.set(static_cast<unsigned char>(source_[at_++]));
                }
            }
            else if (Take("\\d"))
            {
                for (char digit = '0'; digit <= '9'; ++digit)
                {
                    step.set.set(static_cast<unsigned char>(digit));
                }
            }
            else if (Take("."))
            {
                step.set.set();
            }
            else
            {
                step.set.set(static_cast<unsigned char>(source_[at_++]));
            }
            return {step};
        }

        std::string_view source_;
        std::size_t at_ = 0;
    };

    Pattern::Pattern(std::string_view source) : steps_(Parser(source).Parse())
    {
        // Follow everything that can come first.
        std::vector<std::size_t> open{0};
        std::vector<bool> seen(steps_.size(), false);
        while (!open.empty())
        {
            const std::size_t at = open.back();
            open.pop_back();
            if (seen[at])
            {
                continue;
            }
            seen[at] = true;
            const Step& step = steps_[at];
            switch (step.kind)
            {
            case Kind::Character:
                first_ |= step.set;
                break;
            case Kind::Choice:
                open.push_back(at + 1);
                open.push_back(step.target);
                break;
            case Kind::Jump:
            case Kind::Look:
                open.push_back(step.target);
                break;
            case Kind::Start:
                open.push_back(at + 1);
                break;
            case Kind::End:
            case Kind::Done:
                anyStart_ = true;
                break;
            }
        }
    }

    bool Pattern::IsIn(std::string_view text) const
    {
        for (std::size_t at = 0; at <= text.size(); ++at)
        {
            const bool possible = anyStart_ || (at < text.size() && first_[static_cast<unsigned char>(text[at])]);
            if (possible && Match(0, text, at) != kNoMatch)
            {
                return true;
            }
        }
        return false;
    }

    std::size_t Pattern::Match(std::size_t step, std::string_view text, std::size_t at) const
    {
        while (true)
        {
            const Step& now = steps_[step];
            switch (now.kind)
            {
            case Kind::Character:
                if (at >= text.size() || !now.set[static_cast<unsigned char>(text[at])])
                {
                    return kNoMatch;
                }
                ++at;
                ++step;
                break;
            case Kind::Choice:
                if (const std::size_t end = Match(step + 1, text, at); end != kNoMatch)
                {
                    return end;
                }
                step = now.target;
                break;
            case Kind::Jump:
                step = now.target;
                break;
            case Kind::Start:
                if (at != 0)
                {
                    return kNoMatch;
                }
                ++step;
                break;
            case Kind::End:
                if (at != text.size())
                {
                    return kNoMatch;
                }
                ++step;
                break;
            case Kind::Look:
                if (Holds(now, step + 1, text, at) == now.negative)
                {
                    return kNoMatch;
                }
                step = now.target;
                break;
            case Kind::Done:
                return at;
            }
        }
    }

    bool Pattern::Holds(const Step& look, std::size_t step, std::string_view text, std::size_t at) const
    {
        if (!look.behind)
        {
            return Match(step, text, at) != kNoMatch;
        }
        // What stands before this place: try every start.
        const std::string_view before = text.substr(0, at);
        for (std::size_t start = 0; start <= at; ++start)
        {
            if (Match(step, before, start) == at)
            {
                return true;
            }
        }
        return false;
    }
}
