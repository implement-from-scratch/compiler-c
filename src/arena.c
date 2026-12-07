#include "arena.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCK_SIZE (64 * 1024)
#define ALIGN 16

typedef struct block {
    struct block *next;
    size_t size; /* bytes in data */
    size_t used;
    _Alignas(ALIGN) unsigned char data[];
} block_t;

static block_t *g_blocks;

void *arena_alloc(size_t size)
{
    size = (size + ALIGN - 1) & ~(size_t)(ALIGN - 1);
    if (g_blocks == NULL || g_blocks->size - g_blocks->used < size) {
        size_t data_size = size > BLOCK_SIZE ? size : BLOCK_SIZE;
        block_t *b = malloc(sizeof(block_t) + data_size);
        if (b == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        b->size = data_size;
        b->used = 0;
        b->next = g_blocks;
        g_blocks = b;
    }
    void *p = g_blocks->data + g_blocks->used;
    g_blocks->used += size;
    memset(p, 0, size);
    return p;
}

char *arena_strndup(const char *s, size_t n)
{
    char *p = arena_alloc(n + 1);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

void arena_free_all(void)
{
    while (g_blocks) {
        block_t *next = g_blocks->next;
        free(g_blocks);
        g_blocks = next;
    }
}
