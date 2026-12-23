#include "alloc.h"
#include "errors.h"
#include <assert.h>
#include <string.h>
#include <stdalign.h>
#include <stdint.h>
#include <stdlib.h>

// 8 for 32 bit platforms and 16 bit for 64 bit platforms is enough for any standard C type.
#define ALIGNMENT 16
#define ARENA_CHUNK_SIZE (2 * 1024 * 1024)

struct Chunk {
    size_t chunk_size;
    struct Chunk* next;
    alignas(ALIGNMENT) char memory[];
};

#define CHUNK_HEADER_SIZE offsetof(struct Chunk, memory)
#define MANUAL_ALLOC_SIZE (1024 - CHUNK_HEADER_SIZE)

static struct Chunk* chunk_free_list;

static struct Chunk* new_chunk(struct Chunk** link, size_t chunk_size) {
    assert(sizeof(struct Chunk) <= chunk_size);
    if (chunk_size == ARENA_CHUNK_SIZE && chunk_free_list) {
        struct Chunk* chunk = chunk_free_list;
        chunk_free_list = chunk->next;
        return chunk;
    }
    struct Chunk* mem = malloc(chunk_size);
    if (!mem) xdie("out of memory");
    mem->chunk_size = chunk_size;
    mem->next = *link;
    *link = mem;
    return mem;
}

static uintptr_t align_up(uintptr_t value, uintptr_t alignment) {
    return (value + alignment - 1) / alignment * alignment;
}

// Memory is guaranteed to be aligned for any standard C type.
// Fails on out of memory.
void* arena_alloc(Arena* arena, size_t size) {
    if (size > SIZE_MAX - CHUNK_HEADER_SIZE || arena->cursor > UINTPTR_MAX - ALIGNMENT) {
        xdie("allocation size overflow");
    }
    if (size == 0) size = 1;
retry:;

    uintptr_t mem_start = align_up(arena->cursor, ALIGNMENT);
    if (mem_start <= arena->end && size <= arena->end - mem_start) {
        arena->cursor = mem_start + size;
        return (void*) mem_start;
    }
    if (size >= MANUAL_ALLOC_SIZE) {
        return new_chunk(&arena->chunks, size + CHUNK_HEADER_SIZE)->memory;
    }
    struct Chunk* chunk = new_chunk(&arena->chunks, ARENA_CHUNK_SIZE);
    arena->cursor = (uintptr_t) chunk->memory;
    arena->end    = ((uintptr_t) chunk) + ARENA_CHUNK_SIZE;
    goto retry;
}

void arena_free(Arena* arena) {
    struct Chunk* chunk = arena->chunks;
    while (chunk) {
        struct Chunk* next = chunk->next;
        if (chunk->chunk_size == ARENA_CHUNK_SIZE) {
            chunk->next = chunk_free_list;
            chunk_free_list = chunk;
        } else {
            free(chunk);
        }
        chunk = next;
    }
    *arena = (Arena) {0};
}

void* arena_zalloc(Arena* arena, size_t size) {
    void* mem = arena_alloc(arena, size);
    if (size) {
        memset(mem, 0, size);
    }
    return mem;
}
