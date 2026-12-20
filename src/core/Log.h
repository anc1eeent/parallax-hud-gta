// Plain-text log file for diagnosing problems without a debugger.
//
// Usage:
//     parallax::log::Open("ParallaxHUD.log");
//     parallax::log::Info("Detected {}", gameName);

#pragma once

#include <format>
#include <string_view>
#include <utility>

namespace parallax::log
{
    enum class Level
    {
        Info,
        Warning,
        Error,
    };

    // Creates the log file next to the mod's own ASI, replacing the file from the previous run.
    // Messages written before Open() or after a failed Open() are dropped.
    void Open(std::string_view fileName);

    // Appends one line: "[HH:MM:SS.mmm] [level] message". Safe to call from any thread.
    void Write(Level level, std::string_view message);

    template <class... Args>
    void Info(std::format_string<Args...> format, Args&&... args)
    {
        Write(Level::Info, std::format(format, std::forward<Args>(args)...));
    }

    template <class... Args>
    void Warning(std::format_string<Args...> format, Args&&... args)
    {
        Write(Level::Warning, std::format(format, std::forward<Args>(args)...));
    }

    template <class... Args>
    void Error(std::format_string<Args...> format, Args&&... args)
    {
        Write(Level::Error, std::format(format, std::forward<Args>(args)...));
    }
}
