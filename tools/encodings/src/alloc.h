#ifndef ALLOC_H
#define ALLOC_H

#include <stddef.h>
#include <stdint.h>

#define ARENA_INITIALIZER {0}

#ifdef __cplusplus
extern "C" {
#endif

struct Chunk;

typedef struct {
    struct Chunk* chunks;
    uintptr_t cursor;
    uintptr_t end;
} Arena;

// Memory is guaranteed to be aligned for any standard C type.
// Fails on out of memory.
void* arena_alloc(Arena* arena, size_t size);
void* arena_zalloc(Arena* arena, size_t size);

void arena_free(Arena* arena);

#ifdef __cplusplus
}
#endif

#endif // ALLOC_H
