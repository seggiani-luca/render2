#ifndef ARENA_H
#define ARENA_H

#include <stddef.h> // size_t, NULL, offsetof

// -- arena allocator

typedef struct arenaChunk arenaChunk;

// basic arena allocator
typedef struct {
    // first arena chunk
    arenaChunk* first;

    // current arena chunk
    arenaChunk* current;
} arena;

// allocates a new arena 
arena arenaNew();

// allocates from the arena 
void* arenaAlloc(arena* a, size_t size);

// resets an arena
void arenaReset(arena* a);

// frees an arena
void arenaFree(arena* a);

#endif
