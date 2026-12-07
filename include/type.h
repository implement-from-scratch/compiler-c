#ifndef TYPE_H
#define TYPE_H

#include <stdbool.h>
#include <stddef.h>

/*
 * The types of the language, and their sizes on x86-64 Linux:
 *
 *   void       0      only as a function's return type, or behind a pointer
 *   char       1      signed
 *   int        4
 *   T *        8
 *   T[n]       n * sizeof(T)
 *   function   (not an object; a function's type records its signature)
 *
 * Types are built from each other: "char *argv[]" is array-of pointer-to
 * char, a chain of type_t linked through base.
 */

typedef enum { TY_VOID, TY_CHAR, TY_INT, TY_PTR, TY_ARRAY, TY_FUNC } type_kind_t;

typedef struct type type_t;
struct type {
    type_kind_t kind;
    int size;
    int align;
    type_t *base;  /* TY_PTR, TY_ARRAY: what it points to or holds */
    int array_len; /* TY_ARRAY; -1 for "[]" (a parameter: really a pointer) */
    type_t *ret;   /* TY_FUNC */
    type_t **params;
    int nparams;
    bool variadic; /* TY_FUNC: "..." after the parameters */
};

extern type_t *ty_void;
extern type_t *ty_char;
extern type_t *ty_int;

type_t *pointer_to(type_t *base);
type_t *array_of(type_t *base, int len);
type_t *func_type(type_t *ret);

bool is_integer(const type_t *t);
/* A pointer, or an array (which turns into a pointer to its first element
 * when used in an expression). */
bool is_pointer_like(const type_t *t);

/* The type as C would write it, such as "char *[4]", for messages. */
void type_name(const type_t *t, char *out, size_t len);

#endif /* TYPE_H */
