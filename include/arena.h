#ifndef ARENA_H
#define ARENA_H

#include <stddef.h>

/*
 * One arena for the whole compilation. A compiler builds many small
 * objects (tokens, AST nodes, types, symbols) that all live until it
 * exits, so instead of freeing each one, it allocates them from large
 * blocks and frees the blocks together at the end:
 *
 *   g_blocks -> [ next | used | bytes ......... ] -> [ next | ... ] -> NULL
 *                                  ^ bump pointer
 */

/* Returns size zeroed bytes, aligned for any type. Exits if out of memory. */
void *arena_alloc(size_t size);

/* A NUL-terminated copy of the first n bytes of s. */
char *arena_strndup(const char *s, size_t n);

/* Frees every block. */
void arena_free_all(void);

#endif /* ARENA_H */
