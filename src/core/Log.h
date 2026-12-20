// Plain-text log file for diagnosing problems without a debugger.
//
// Usage:
//     parallax::log::Open("ParallaxHUD.log");
//     parallax::log::Info("Detected {}", gameName);

#pragma once

#include <filesystem>
#include <format>
#include <string>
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

    // Converts a path to UTF-8 for the log. Paths from the game arrive in the Windows ANSI code page,
    // so non-English folder names (such as a localized Documents folder) would otherwise be garbled.
    inline std::string ToUtf8(const std::filesystem::path& path)
    {
        const std::u8string text = path.u8string();
        return std::string(text.begin(), text.end());
    }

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
