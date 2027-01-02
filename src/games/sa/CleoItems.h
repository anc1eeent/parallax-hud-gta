// The items that scripts attach to people and objects with CLEO+, such as a weapon on the back, as CLEO+ keeps them in
// memory. Found by sdksahintr-lab.
//
// Only the parts that are needed to tell whether an item can be drawn. Nothing here needs the game, so the tests can use it.

#pragma once

#include <cstddef>
#include <cstdint>

namespace parallax::sa::cleo_items
{
    // The beginnings of the objects of RenderWare. CleoPlusFix.cpp compares them with plugin-sdk.
    struct Frame
    {
        std::uint8_t type; // kFrame
        std::uint8_t other[3];
        const Frame* parent;
        std::uint8_t matrices[0x98];
        const Frame* root; // the topmost frame, which is its own root
    };
    struct Clump
    {
        std::uint8_t type; // kClump
        std::uint8_t other[3];
        const Frame* frame;
    };
    struct Atomic
    {
        std::uint8_t type; // kAtomic
        std::uint8_t other[3];
        const Frame* frame;
        std::uint8_t rest[0x40];
        const void* draw; // the function that draws it
    };
    constexpr std::uint8_t kFrame = 0;
    constexpr std::uint8_t kAtomic = 1;
    constexpr std::uint8_t kClump = 2;

    // A model that a script has loaded from a file of its own. Several items can share it.
    struct Model
    {
        const Clump* clump;
        const Atomic* atomic;
        int textures;
        int users;
        int isLoaded;
    };

    struct Item
    {
        void* owner;
        const Clump* clump;
        const Frame* frame;
        const Atomic* atomic;
        const Model* model; // or null for a model of the game
        std::uint8_t place[0x3C];
        std::uint8_t isVisible;
        std::uint8_t other[3];
    };

    // True if everything that CLEO+ follows to draw the item is still there. It takes the same way as CLEO+ does.
    bool CanDraw(const Item& item);
}
