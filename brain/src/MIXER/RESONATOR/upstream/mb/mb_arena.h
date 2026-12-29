// Memory arena: one block from the system, handed out by bumping a pointer.
// Everything a plugin needs is allocated from it when the plugin is created
// or activated, never on the audio thread.

#pragma once

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <sys/mman.h>
#endif

struct mb_arena {
    unsigned char* base;
    size_t size;
    size_t used;
};

// Returns false if the system allocation fails.
//
// On Linux and macOS each arena is its own mapping, away from the heap:
// the host shares the heap with everything it loads, and in Reaper a
// bitmap's rows once ran on into Granular 1's processor, the block after
// it (docs/upstream.md, the correlator patch). A mapping of its own can't
// be reached that way.
inline bool mb_arena_init(mb_arena* a, size_t size)
{
    a->used = 0;
#if defined(_WIN32)
    a->base = size ? (unsigned char*)malloc(size) : NULL;
#else
    void* m = size ? mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0) : MAP_FAILED;
    a->base = m == MAP_FAILED ? NULL : (unsigned char*)m;
#endif
    a->size = a->base ? size : 0;
    return a->base != NULL;
}

inline void mb_arena_free(mb_arena* a)
{
#if defined(_WIN32)
    free(a->base);
#else
    if (a->base)
        munmap(a->base, a->size);
#endif
    a->base = NULL;
    a->size = a->used = 0;
}

// Zeroed, 64-byte aligned. Returns NULL when the arena is full.
inline void* mb_arena_alloc(mb_arena* a, size_t size)
{
    size_t start = (a->used + 63) & ~(size_t)63;
    if (start + size > a->size)
        return NULL;
    a->used = start + size;
    memset(a->base + start, 0, size);
    return a->base + start;
}

#define MB_ARENA_NEW(a, type, count) \
    ((type*)mb_arena_alloc((a), sizeof(type) * (size_t)(count)))
