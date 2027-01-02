#include "doctest/doctest.h"

#include <cstdint>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include "core/Memory.h"
#include "games/sa/CleoItems.h"

using namespace parallax;
using namespace parallax::sa::cleo_items;

namespace
{
    // An item with a model that a script has loaded, as it is when all is well.
    struct Scene
    {
        Frame frame{};
        Clump clump{};
        Model model{};
        Item item{};

        Scene()
        {
            frame.type = kFrame;
            frame.root = &frame;
            clump.type = kClump;
            clump.frame = &frame;
            model.clump = &clump;
            item.model = &model;
            item.isVisible = 1;
        }
    };

    template <class Object>
    const Object* Nowhere()
    {
        return reinterpret_cast<const Object*>(static_cast<std::uintptr_t>(0xFF898F90)); // as in the crash of #140
    }
}

TEST_CASE("memory that isn't there can't be read")
{
    const int value = 0;
    CHECK(memory::CanRead(&value, sizeof(value)));
    CHECK_FALSE(memory::CanRead(&value, 0));
    CHECK_FALSE(memory::CanRead(nullptr, 4));
    CHECK_FALSE(memory::CanRead(reinterpret_cast<const void*>(std::uintptr_t{16}), 4));

    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    const SIZE_T page = system.dwPageSize;
    auto* pages = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 2 * page, MEM_RESERVE, PAGE_NOACCESS));
    REQUIRE(pages);
    REQUIRE(VirtualAlloc(pages, page, MEM_COMMIT, PAGE_READWRITE));
    CHECK(memory::CanRead(pages, page));
    CHECK_FALSE(memory::CanRead(pages + page - 4, 8)); // the second half is missing
    VirtualFree(pages, 0, MEM_RELEASE);
}

TEST_CASE("an item of CLEO+ with a whole model is drawn")
{
    Scene scene;
    CHECK(CanDraw(scene.item));

    Frame root{};
    root.root = &root;
    scene.frame.root = &root;
    CHECK(CanDraw(scene.item));

    SUBCASE("with a clump of its own, when the shared model has none")
    {
        scene.model.clump = nullptr;
        scene.item.clump = &scene.clump;
        CHECK(CanDraw(scene.item));
    }
    SUBCASE("with a single atomic")
    {
        Atomic atomic{};
        atomic.type = kAtomic;
        atomic.draw = &root;
        scene.item.model = nullptr;
        scene.item.atomic = &atomic;
        scene.item.frame = &scene.frame;
        CHECK(CanDraw(scene.item));
        atomic.draw = nullptr;
        CHECK_FALSE(CanDraw(scene.item));
        atomic.draw = &root;
        atomic.type = kClump;
        CHECK_FALSE(CanDraw(scene.item));
    }
}

TEST_CASE("an item of CLEO+ that has lost its model isn't drawn")
{
    Scene scene;
    SUBCASE("the shared model is gone")
    {
        scene.item.model = Nowhere<Model>();
    }
    SUBCASE("the shared model leads nowhere")
    {
        scene.model.clump = Nowhere<Clump>();
    }
    SUBCASE("something else is in its place now")
    {
        scene.clump.type = 0x40;
    }
    SUBCASE("the clump has no frame")
    {
        scene.clump.frame = nullptr;
    }
    SUBCASE("the frame is gone")
    {
        scene.clump.frame = Nowhere<Frame>();
    }
    SUBCASE("the frame belongs to nothing")
    {
        scene.frame.root = nullptr;
    }
    SUBCASE("the root isn't one")
    {
        Frame root{};
        root.root = &scene.frame;
        scene.frame.root = &root;
        CHECK_FALSE(CanDraw(scene.item));
        return;
    }
    SUBCASE("there is no model at all")
    {
        scene.item.model = nullptr;
    }
    CHECK_FALSE(CanDraw(scene.item));
}
