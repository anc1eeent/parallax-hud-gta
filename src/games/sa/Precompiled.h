// Headers that most files of the plugin need and that hardly ever change. The compiler reads them once and keeps the
// result, because <plugin.h> alone takes it longer than all the rest of most files.
//
// The project includes this header everywhere by itself. The other files still name everything that they use.

#pragma once

// The min and max macros of <windows.h> would break std::min and std::max.
#define NOMINMAX

#include <plugin.h>
#include <CMenuManager.h>
#include <RenderWare.h>
#include <d3d9.h>
#include <extensions/Screen.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
