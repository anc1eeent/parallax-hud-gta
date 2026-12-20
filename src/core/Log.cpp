#include "core/Log.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

// Provided by the MSVC linker: the start of the module this code is linked into,
// which is the mod's ASI rather than the game executable.
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace parallax::log
{
    namespace
    {
        // The file and its lock live in a function-local static. A plain global could still be
        // unconstructed when another file's global (such as the plugin object) calls Open(),
        // because C++ does not define the initialization order of globals across files.
        struct State
        {
            std::mutex mutex;
            std::ofstream file;
        };

        State& GetState()
        {
            static State state;
            return state;
        }

        std::filesystem::path ModuleDirectory()
        {
            std::wstring path(MAX_PATH, L'\0');
            for (;;)
            {
                const DWORD length = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase),
                                                        path.data(), static_cast<DWORD>(path.size()));
                if (length == 0)
                {
                    return {};
                }
                if (length < path.size())
                {
                    path.resize(length);
                    return std::filesystem::path(path).parent_path();
                }
                // The path didn't fit: grow the buffer and try again.
                path.resize(path.size() * 2);
            }
        }

        std::string_view LevelName(Level level)
        {
            switch (level)
            {
            case Level::Info:
                return "info";
            case Level::Warning:
                return "warning";
            case Level::Error:
                return "error";
            }
            return "unknown";
        }
    }

    void Open(std::string_view fileName)
    {
        State& state = GetState();
        const std::lock_guard lock(state.mutex);

        // std::ios::trunc empties the file left by the previous run.
        state.file.open(ModuleDirectory() / fileName, std::ios::out | std::ios::trunc);
    }

    void Write(Level level, std::string_view message)
    {
        SYSTEMTIME time;
        GetLocalTime(&time);

        const std::string line = std::format("[{:02}:{:02}:{:02}.{:03}] [{}] {}\n", time.wHour, time.wMinute,
                                             time.wSecond, time.wMilliseconds, LevelName(level), message);

        State& state = GetState();
        const std::lock_guard lock(state.mutex);
        if (!state.file.is_open())
        {
            return;
        }

        // Flushing every line keeps the log complete even if the game crashes right after.
        state.file << line;
        state.file.flush();
    }
}
