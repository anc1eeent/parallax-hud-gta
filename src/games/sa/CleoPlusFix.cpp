#include "games/sa/CleoPlusFix.h"

#include <plugin.h>
#include <safetyhook.hpp>
#include <CObject.h>
#include <CPed.h>
#include <CPools.h>
#include <RenderWare.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "core/Guard.h"
#include "core/Log.h"
#include "core/Memory.h"
#include "games/sa/CleoItems.h"
#include "games/sa/Hooks.h"

namespace parallax::sa::cleo_plus_fix
{
    namespace
    {
        using cleo_items::Item;

        static_assert(sizeof(cleo_items::Model) == 0x14);
        static_assert(sizeof(Item) == 0x54);
        static_assert(offsetof(Item, model) == 0x10);
        static_assert(offsetof(Item, isVisible) == 0x50);
        static_assert(offsetof(cleo_items::Frame, root) == offsetof(RwFrame, root));
        static_assert(offsetof(cleo_items::Clump, frame) == offsetof(RpClump, object.parent));
        static_assert(offsetof(cleo_items::Atomic, frame) == offsetof(RpAtomic, object.object.parent));
        static_assert(offsetof(cleo_items::Atomic, draw) == offsetof(RpAtomic, renderCallBack));
        static_assert(cleo_items::kFrame == rwFRAME && cleo_items::kClump == rpCLUMP && cleo_items::kAtomic == rpATOMIC);

        // The two functions of CLEO+ that draw the items, as distances from its beginning in the version of September 2023.
        struct Drawing
        {
            const char* name;
            std::uintptr_t function;
            std::string_view beginning;
            std::uintptr_t load; // mov eax, [owners]: where it finds what it keeps about every owner
            std::uintptr_t use;  // where it takes the frame of the model
            std::string_view useCode;
            std::size_t items; // in what it keeps about one owner: the beginning and the end of the list
        };
        using namespace std::string_view_literals;
        constexpr Drawing kOfPeople{"the items of people in CLEO+", 0x13C40, "\x55\x8B\xEC\x83\xEC\x38\xA1"sv,
                                    0x13C60, 0x13D3E, "\x8B\x40\x04\x89\x45\xD8"sv, 0x9C};
        constexpr Drawing kOfObjects{"the items of objects in CLEO+", 0x13990, "\x55\x8B\xEC\x83\xEC\x34\xA1"sv,
                                     0x139BE, 0x13A50, "\x8B\x7B\x04\x0F\x10\x01"sv, 0x00};

        // What CLEO+ keeps about every person or object, in the order of the game's pool.
        using Owners = std::uint8_t* const* const*;
        Owners gPeople = nullptr;
        Owners gObjects = nullptr;

        // Never destroyed: when the game ends, Windows may take CLEO+ away first, and then its code can't be put back.
        SafetyHookInline& PeopleHook()
        {
            static SafetyHookInline& hook = *new SafetyHookInline;
            return hook;
        }

        SafetyHookInline& ObjectsHook()
        {
            static SafetyHookInline& hook = *new SafetyHookInline;
            return hook;
        }

        struct List
        {
            Item** begin = nullptr;
            Item** end = nullptr;
        };

        // CLEO+ itself follows these pointers right afterwards, and nearly all owners have no items.
        List ItemsOf(Owners owners, const Drawing& drawing, int index, int size)
        {
            List list;
            if (index >= 0 && index < size && *owners && (*owners)[index])
            {
                std::memcpy(&list, (*owners)[index] + drawing.items, sizeof(list));
            }
            return list;
        }

        void HideBroken(const List& list, const char* owner, int model)
        {
            constexpr int kMostLines = 5;
            static int lines = 0;
            for (Item** at = list.begin; at < list.end; ++at)
            {
                Item* const item = *at;
                if (!memory::CanRead(item, sizeof(Item)) || !item->isVisible || cleo_items::CanDraw(*item))
                {
                    continue;
                }
                item->isVisible = 0;
                if (lines < kMostLines)
                {
                    ++lines;
                    log::Warning("CLEO+: an item on {} (model {}) has lost its own model. It is hidden now, because drawing it "
                                 "would crash the game. A script of CLEO has probably removed an item twice{}",
                                 owner, model, lines == kMostLines ? ". More of them are not written here" : "");
                }
            }
        }

        void __stdcall DrawItemsOfPerson(CPed* ped)
        {
            const auto* pool = CPools::ms_pPedPool;
            if (ped && pool)
            {
                const List list = ItemsOf(gPeople, kOfPeople, CPools::ms_pPedPool->GetIndex(ped), pool->m_nSize);
                if (list.begin != list.end)
                {
                    Guarded("checking the items of CLEO+", [&] { HideBroken(list, "a person", ped->m_nModelIndex); });
                }
            }
            PeopleHook().stdcall<void>(ped);
        }

        // CLEO+ calls it for everything that is drawn, also for buildings and cars.
        void __stdcall DrawItemsOfObject(CEntity* entity)
        {
            const auto* pool = CPools::ms_pObjectPool;
            if (entity && pool && entity->m_nType == ENTITY_TYPE_OBJECT)
            {
                const int index = CPools::ms_pObjectPool->GetIndex(static_cast<CObject*>(entity));
                const List list = ItemsOf(gObjects, kOfObjects, index, pool->m_nSize);
                if (list.begin != list.end)
                {
                    Guarded("checking the items of CLEO+", [&] { HideBroken(list, "an object", entity->m_nModelIndex); });
                }
            }
            ObjectsHook().stdcall<void>(entity);
        }

        // Null if this version of CLEO+ has other code there.
        Owners FindOwners(std::uintptr_t cleoPlus, const Drawing& drawing)
        {
            const auto is = [cleoPlus](std::uintptr_t at, std::string_view code)
            {
                const auto* place = reinterpret_cast<const void*>(cleoPlus + at);
                return memory::CanRead(place, code.size()) && std::memcmp(place, code.data(), code.size()) == 0;
            };
            if (!is(drawing.function, drawing.beginning) || !is(drawing.load, "\xA1"sv) || !is(drawing.use, drawing.useCode))
            {
                return nullptr;
            }
            Owners owners = nullptr;
            std::memcpy(&owners, reinterpret_cast<const void*>(cleoPlus + drawing.load + 1), sizeof(owners));
            return memory::CanRead(owners, sizeof(*owners)) ? owners : nullptr;
        }

        bool Protect(std::uintptr_t cleoPlus, const Drawing& drawing, Owners& owners, SafetyHookInline& hook,
                     void* replacement)
        {
            owners = FindOwners(cleoPlus, drawing);
            return owners && hooks::Create(hook, cleoPlus + drawing.function, replacement, drawing.name);
        }

        // CLEO loads its plugins after this mod, so the first worlds ask until it is there.
        void LookForCleoPlus()
        {
            static bool isDone = false;
            const HMODULE cleoPlus = isDone ? nullptr : GetModuleHandleW(L"CLEO+.cleo");
            if (!cleoPlus)
            {
                return;
            }
            isDone = true;
            const auto base = reinterpret_cast<std::uintptr_t>(cleoPlus);
            const bool people = Protect(base, kOfPeople, gPeople, PeopleHook(),
                                        reinterpret_cast<void*>(&DrawItemsOfPerson));
            const bool objects = Protect(base, kOfObjects, gObjects, ObjectsHook(),
                                         reinterpret_cast<void*>(&DrawItemsOfObject));
            if (people && objects)
            {
                log::Info("CLEO+: its items are checked before they are drawn");
            }
            else
            {
                log::Warning("CLEO+: this version isn't known, so its items aren't checked (people: {}, objects: {})",
                             people ? "yes" : "no", objects ? "yes" : "no");
            }
        }
    }

    void Install()
    {
        plugin::Events::initGameEvent.before += [] { Guarded("looking for CLEO+", &LookForCleoPlus); };
        plugin::Events::initGameEvent.after += [] { Guarded("looking for CLEO+", &LookForCleoPlus); };
        plugin::Events::reInitGameEvent.before += [] { Guarded("looking for CLEO+", &LookForCleoPlus); };
    }
}
