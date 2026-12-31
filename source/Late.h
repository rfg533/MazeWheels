// For a mod that starts after the game has read its parts. VISE loads plugins seconds after the game's start, so on some launchers
// the functions that add a part are never called again. Then the mod calls them itself, for its own parts only, and does what the game
// does at the end of its loading: sorts the catalogue and links the new entries. The game looks every part up by its id.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace maze {

// A build for a test lets the game's loading pass, as if the mod had started too late.
#ifdef MAZE_LATE_TEST
constexpr bool LATE_TEST = true;
#else
constexpr bool LATE_TEST = false;
#endif

struct LateCatalogue {
    void** methods;
    uint8_t unknown8[8];
    uint32_t capacity, count;
    uint32_t* offsets; // from the catalogues' base
    bool canSort, unsorted, changed, unknown23, hasNew;
};
static_assert(offsetof(LateCatalogue, offsets) == 0x18 && offsetof(LateCatalogue, hasNew) == 0x24);
constexpr size_t LATE_ID = 0x20, LATE_IN_USE = 0x19; // in an entry

struct Late {
    uint8_t* game;
    void* (*allocate)(size_t align, size_t size) = nullptr; // the game's own, it may free the list one day
    void (*link)(LateCatalogue* catalogue) = nullptr;       // links the entries marked as new and only them

    explicit Late(uint8_t* image) : game(image) {
        const uint8_t memory[] = {0x48, 0x89, 0xC8, 0x48, 0x89, 0xD1, 0x48, 0x89, 0xC2, 0xE9}, all[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x79, 0x24, 0x01};
        if (!memcmp(game + 0x4D9C140, memory, sizeof(memory))) allocate = (decltype(allocate))(game + 0x4D9C140);
        if (!memcmp(game + 0x2E0EF70, all, sizeof(all))) link = (decltype(link))(game + 0x2E0EF70);
    }
    bool Known() const { return allocate && link; }
    uint8_t* Base() const { return *(uint8_t**)(game + 0xAB83EC0); }
    LateCatalogue* At(uintptr_t rva) const { return *(LateCatalogue**)(game + rva); }

    // The game is done with it: sorted, and everything in it linked.
    bool Loaded(uintptr_t rva) const {
        const LateCatalogue* c = At(rva);
        return Base() && c && c->offsets && c->count && c->canSort && !c->unsorted && !c->hasNew;
    }

    // Room for more, so that the game's function never frees the list while something reads it. A reader that comes between the
    // new count and the new entry finds the last entry again instead of nothing.
    bool MakeRoom(uintptr_t rva, uint32_t more) const {
        LateCatalogue* c = At(rva);
        const uint32_t size = c->count + more + 64;
        auto* list = (uint32_t*)allocate(sizeof(uint32_t), size * sizeof(uint32_t));
        if (!list) return false;
        memcpy(list, c->offsets, c->count * sizeof(uint32_t));
        std::fill(list + c->count, list + size, c->offsets[c->count - 1]);
        InterlockedExchangePointer((void* volatile*)&c->offsets, list); // the old list is never freed
        c->capacity = size;
        return true;
    }

    // Sorts a copy and puts it in place at once. Until then the game searches the list from its start.
    template <typename Id>
    bool Finish(uintptr_t rva) const {
        LateCatalogue* c = At(rva);
        uint8_t* base = Base();
        auto* list = (uint32_t*)allocate(sizeof(uint32_t), c->capacity * sizeof(uint32_t));
        if (!list) return false;
        memcpy(list, c->offsets, c->capacity * sizeof(uint32_t));
        std::stable_sort(list, list + c->count, [base](uint32_t a, uint32_t b) {
            return (a ? *(Id*)(base + a + LATE_ID) : 0) < (b ? *(Id*)(base + b + LATE_ID) : 0);
        });
        InterlockedExchangePointer((void* volatile*)&c->offsets, list);
        MemoryBarrier();
        c->unsorted = false;
        link(c);
        return true;
    }

    // The definition of an entry, null when it isn't there.
    template <typename Id>
    uint8_t* Definition(uintptr_t rva, Id id) const {
        const LateCatalogue* c = At(rva);
        for (uint32_t i = 0; i < c->count; i++) {
            uint8_t* entry = c->offsets[i] ? Base() + c->offsets[i] : nullptr;
            if (entry && entry[LATE_IN_USE] && *(Id*)(entry + LATE_ID) == id) return *(uint8_t**)(entry + 0x10);
        }
        return nullptr;
    }
};

} // namespace maze
