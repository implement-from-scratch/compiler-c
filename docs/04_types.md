# Chapter 04: Types

Before it can generate code for `x = a[i] + 1`, the compiler must know how big `x` is (it stores 1, 4, or 8 bytes), whether `a` is an array (then `a[i]` is somewhere in memory `i` elements on) and how big an element is, and whether the program is even allowed to do this. All of that is in the types.

## The type structure

```c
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
```

```c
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
```

`int`, `char`, and `void` exist once each, as shared objects. A pointer or array type is built on top of another type, so types form chains: `char **` is a pointer whose `base` is a pointer whose `base` is `char`. Size and alignment are computed when the type is built:

```c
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
```

## Declarators

C's declaration syntax is built around the idea that a declaration looks like the variable's use. `int *p` says that `*p` is an `int`; `int a[3]` says that `a[i]` is an `int`. So the type is split in two: the *declaration specifier* before the name (`int`) and the *declarator* around it (`*p`, `a[3]`):

```c
/* "*"* name suffix. With abstract set (in a prototype) the name may be
 * left out, and *name is NULL. */
static type_t *declarator(type_t *ty, char **name, const char **loc, bool abstract)
{
    while (consume("*")) {
        ty = pointer_to(ty);
    }
    *loc = tok->loc;
    *name = NULL;
    if (tok->kind == TK_IDENT) {
        *name = get_ident();
    } else if (!abstract) {
        error_at(tok->loc, "expected a name");
    }
    return type_suffix(ty);
}
```

Stars come before the name, and each wraps the type so far in a pointer. Suffixes come after it: `(...)` makes a function type, `[n]` an array type. Array suffixes apply from the right, so that `int a[2][3]` is an array of 2 elements, each an array of 3 `int`:

```c
/* "(params)" or "[n]" after the name. "int a[2][3]" is an array of two
 * arrays of three ints, so the suffixes are applied from the right. */
static type_t *type_suffix(type_t *ty)
{
    if (consume("(")) {
        return func_params(ty);
    }
    if (consume("[")) {
        int len = -1;
        if (!equal("]")) {
            if (tok->kind != TK_NUM || tok->value <= 0 || tok->value > (1 << 24)) {
                error_at(tok->loc, "expected an array size from 1 to %d", 1 << 24);
            }
            len = (int)tok->value;
            tok++;
        }
        skip("]");
        type_t *elem = type_suffix(ty);
        if (elem->kind == TY_FUNC || elem->kind == TY_VOID ||
            (elem->kind == TY_ARRAY && elem->array_len < 0)) {
            type_error(tok->loc, "invalid array element", elem);
        }
        return array_of(elem, len);
    }
    return ty;
}
```

`type_suffix` reads `[2]`, then recursively builds the element type from `[3]` and `int`, and only then wraps it: `array_of(array_of(int, 3), 2)`, 24 bytes. A function suffix collects the parameter types into the function type, and their names into `g_param_names`, which the function definition that follows uses to create the parameters as local variables.

`cmini` leaves out C's parenthesized declarators, which exist for function pointers: in `int (*fp)(int)`, the parentheses make `fp` a pointer to a function rather than a function returning a pointer.

## Typing the tree

Once an expression is parsed, `add_type` walks it bottom-up and gives every node a type. Operands are typed first, so each case can look at its operands' types:

```c
        case ND_DEREF:
            if (!is_pointer_like(n->lhs->type)) {
                type_error(n->loc, "cannot dereference this", n->lhs->type);
            }
            if (n->lhs->type->base->kind == TY_VOID) {
                error_at(n->loc, "cannot dereference a void pointer");
            }
            n->type = n->lhs->type->base;
            return;
```

This is also where most type errors are found. Dereferencing an `int` is an error with the position of the `*`:

```text
tests/errors/deref_int.c:5:12: error: cannot dereference this (type int)
        return *x;
               ^
```

The rules follow C closely, but `cmini` is stricter in places where C only warns. It rejects `return;` in a function that returns `int`, and calls to functions without a prototype, which C89 allowed (assuming the function returned `int`) and C99 removed.

## Values of different sizes

The code generator computes every value in a 64-bit register, whatever its type. Types matter at three moments: when a value is loaded from memory, when it is stored, and when pointer arithmetic scales an offset. A `char` is loaded with sign extension from 1 byte to 8, an `int` from 4 to 8, a pointer as all 8 bytes. A store writes the low 1, 4, or 8 bytes of the register.

This is close to C's *integer promotions*, under which a `char` in an expression is promoted to `int` before arithmetic. `cmini` promotes everything to 64 bits instead of 32, which gives the same results as long as no `int` arithmetic overflows. When it does, C says the behavior is undefined, so neither result is wrong, but the two compilers may disagree.
