// The tests of ParallaxHUD: everything that can be checked without the game.
//
//     ParallaxHUD.Tests.exe                          runs all tests
//     ParallaxHUD.Tests.exe --bake <game> <file>     makes the map from a real game folder and tells how long it took

#define DOCTEST_CONFIG_IMPLEMENT
#include "doctest/doctest.h"

#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string_view>

#include "core/Log.h"
#include "core/bake/Progress.h"
#include "core/bake/Workers.h"
#include "games/sa/bake/Baker.h"

namespace
{
    int Bake(const std::filesystem::path& game, const std::filesystem::path& target)
    {
        using Clock = std::chrono::steady_clock;
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        if (!file)
        {
            std::printf("The file can't be written: %s\n", target.string().c_str());
            return 1;
        }
        parallax::log::Open("ParallaxHUD.Tests.log");
        const parallax::bake::Workers workers(parallax::bake::Workers::SensibleCount());
        parallax::bake::Progress progress;
        const Clock::time_point start = Clock::now();
        try
        {
            parallax::sa::baker::BakeMap(game, workers, progress, file);
        }
        catch (const std::exception& error)
        {
            std::printf("The map can't be made: %s\n", error.what());
            return 1;
        }
        const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
        std::printf("%d threads made the map in %lld ms. The steps are in ParallaxHUD.Tests.log\n", workers.Count(),
                    static_cast<long long>(time.count()));
        return 0;
    }
}

int main(int count, char** arguments)
{
    if (count == 4 && std::string_view(arguments[1]) == "--bake")
    {
        return Bake(arguments[2], arguments[3]);
    }
    return doctest::Context(count, arguments).run();
}
