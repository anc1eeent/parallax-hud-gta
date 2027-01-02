#include "games/sa/CleoItems.h"

#include "core/Memory.h"

namespace parallax::sa::cleo_items
{
    namespace
    {
        // Memory that was given back can often still be read, but something else is in it then. So the type counts too.
        template <class Object>
        bool Is(const Object* object, std::uint8_t type)
        {
            return reinterpret_cast<std::uintptr_t>(object) % alignof(void*) == 0 &&
                   memory::CanRead(object, sizeof(Object)) && object->type == type;
        }

        bool IsFrame(const Frame* frame)
        {
            return Is(frame, kFrame) && Is(frame->root, kFrame) && frame->root->root == frame->root;
        }
    }

    bool CanDraw(const Item& item)
    {
        if (item.model && !memory::CanRead(item.model, sizeof(Model)))
        {
            return false;
        }
        const Clump* clump = item.model && item.model->clump ? item.model->clump : item.clump;
        if (clump)
        {
            return Is(clump, kClump) && IsFrame(clump->frame);
        }
        if (item.atomic && (!Is(item.atomic, kAtomic) || !memory::CanRead(item.atomic->draw, 1)))
        {
            return false;
        }
        return IsFrame(item.frame);
    }
}
