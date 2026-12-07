#include "type.h"

#include "arena.h"

#include <stdio.h>
#include <string.h>

static type_t g_void = {.kind = TY_VOID, .size = 0, .align = 1};
static type_t g_char = {.kind = TY_CHAR, .size = 1, .align = 1};
static type_t g_int = {.kind = TY_INT, .size = 4, .align = 4};

type_t *ty_void = &g_void;
type_t *ty_char = &g_char;
type_t *ty_int = &g_int;

type_t *pointer_to(type_t *base)
{
    type_t *t = arena_alloc(sizeof(*t));
    t->kind = TY_PTR;
    t->size = 8;
    t->align = 8;
    t->base = base;
    return t;
}

type_t *array_of(type_t *base, int len)
{
    type_t *t = arena_alloc(sizeof(*t));
    t->kind = TY_ARRAY;
    t->size = len > 0 ? base->size * len : 0;
    t->align = base->align;
    t->base = base;
    t->array_len = len;
    return t;
}

type_t *func_type(type_t *ret)
{
    type_t *t = arena_alloc(sizeof(*t));
    t->kind = TY_FUNC;
    t->ret = ret;
    return t;
}

bool is_integer(const type_t *t)
{
    return t->kind == TY_CHAR || t->kind == TY_INT;
}

bool is_pointer_like(const type_t *t)
{
    return t->kind == TY_PTR || t->kind == TY_ARRAY;
}

void type_name(const type_t *t, char *out, size_t len)
{
    switch (t->kind) {
        case TY_VOID:
            snprintf(out, len, "void");
            return;
        case TY_CHAR:
            snprintf(out, len, "char");
            return;
        case TY_INT:
            snprintf(out, len, "int");
            return;
        case TY_FUNC:
            snprintf(out, len, "function");
            return;
        case TY_PTR:
        case TY_ARRAY: {
            char base[128];
            type_name(t->base, base, sizeof(base));
            if (t->kind == TY_PTR) {
                snprintf(out, len, "%s *", base);
            } else {
                snprintf(out, len, "%s[%d]", base, t->array_len);
            }
            return;
        }
    }
}
