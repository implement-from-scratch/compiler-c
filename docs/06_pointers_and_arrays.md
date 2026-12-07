# Chapter 06: Pointers and Arrays

C's pointers and arrays are where the type system and the code generator meet. Most of the work happens in the parser, which rewrites array and pointer operations into plain arithmetic on addresses, so the code generator never sees an array subscript.

## Pointer arithmetic

If `p` points at an `int`, `p + 1` points at the next `int`, four bytes further on. The integer is *scaled* by the size of what the pointer points at:

```c
/* p + n, scaled when p is a pointer: p + 1 is the next element, sizeof(*p)
 * bytes further on. */
static node_t *new_add(node_t *lhs, node_t *rhs, const char *loc)
{
    add_type(lhs);
    add_type(rhs);
    if (is_integer(lhs->type) && is_integer(rhs->type)) {
        return new_binary(ND_ADD, lhs, rhs, loc);
    }
    if (is_pointer_like(lhs->type) && is_pointer_like(rhs->type)) {
        error_at(loc, "cannot add two pointers");
    }
    if (!is_pointer_like(lhs->type)) {
        node_t *t = lhs; /* n + p: the same as p + n */
        lhs = rhs;
        rhs = t;
    }
    check_integer(rhs);
    if (lhs->type->base->size == 0) {
        error_at(loc, "arithmetic on a pointer to void");
    }
    rhs = new_binary(ND_MUL, rhs, new_num(lhs->type->base->size, loc), loc);
    return new_binary(ND_ADD, lhs, rhs, loc);
}
```

`n + p` is allowed too and means the same, so the operands are swapped if the integer comes first. Adding two pointers means nothing and is an error.

Subtraction has one more case. `q - p` for two pointers into the same array is the number of elements between them, so the byte difference is divided by the element size:

```c
    check_scalar(rhs);
    node_t *bytes = new_binary(ND_SUB, lhs, rhs, loc);
    bytes->type = ty_int;
    return new_binary(ND_DIV, bytes, new_num(size, loc), loc);
```

## Arrays become pointers

In almost every expression, an array is converted to a pointer to its first element. C calls this *decay*. `cmini` implements it in two places:

- The type of `a + 1`, where `a` is an `int[10]`, is `int *` (`add_type` uses the array's element type as the pointer's base).
- The code generator does not load an array's value: the address of the variable, which it computes first, *is* the address of the first element:

```c
/* Replaces the address in %rax with the value stored there. An array is
 * not loaded: used as a value, it means the address of its first element. */
static void load(const type_t *t)
{
    switch (t->kind) {
        case TY_ARRAY:
            return;
        case TY_CHAR:
            emit("  movsbq (%%rax), %%rax"); /* sign-extend 1 byte to 8 */
            return;
        case TY_INT:
            emit("  movslq (%%rax), %%rax"); /* sign-extend 4 bytes to 8 */
            return;
        default:
            emit("  mov (%%rax), %%rax");
            return;
    }
}
```

The exceptions are `sizeof` (the size of the whole array) and `&` (the address of the array).

## Subscripts

`a[i]` is defined in C as `*(a + i)`, and that is exactly how the parser builds it:

```c
        if (consume("[")) {
            node_t *index = expr();
            skip("]");
            n = new_unary(ND_DEREF, new_add(n, index, loc), loc); /* a[i] is *(a + i) */
            continue;
```

Because addition commutes, `i[a]` works too (the `pointers.c` test uses `3[a]`). For `int a[3][4]`, `a[i][j]` is `*(*(a + i) + j)`. `a + i` steps over rows, scaled by the row size of 16 bytes; dereferencing gives the row, an `int[4]`, which decays to a pointer to its first `int`; adding `j` steps 4 bytes at a time. The unit test checks those two scale factors in the tree.

## Assignment operators

`a += b` is not quite `a = a + b`: `a` must be evaluated once. In `p[i++] += 2`, the `i++` must happen once, not twice. The parser computes `a`'s address once, into a hidden local:

```c
/*
 * a op= b, and ++/--, which are a += 1 and a -= 1. The address of a is
 * computed once into a hidden local, so that in p[i++] += 2 the i++
 * happens once:
 *
 *   tmp = &a, *tmp = *tmp op b
 */
static node_t *compound_assign(node_t *lhs, node_kind_t op, node_t *rhs, const char *loc)
{
    add_type(lhs);
    add_type(rhs);
    if (!is_lvalue(lhs) || lhs->type->kind == TY_ARRAY) {
        error_at(lhs->loc, "cannot assign to this expression");
    }
    obj_t *tmp = new_local("", pointer_to(lhs->type), loc);
    node_t *save = new_binary(ND_ASSIGN, new_var_node(tmp, loc), new_unary(ND_ADDR, lhs, loc), loc);
    node_t *target = new_unary(ND_DEREF, new_var_node(tmp, loc), loc);
    node_t *current = new_unary(ND_DEREF, new_var_node(tmp, loc), loc);
    node_t *value;
    if (op == ND_ADD) {
        value = new_add(current, rhs, loc);
    } else if (op == ND_SUB) {
        value = new_sub(current, rhs, loc);
    } else {
        value = new_binary(op, current, rhs, loc);
    }
    return new_binary(ND_COMMA, save, new_binary(ND_ASSIGN, target, value, loc), loc);
}
```

The hidden local has an empty name, which no identifier can match, so the program cannot see it.

The increment and decrement operators are compound assignments too. `++a` is `a += 1`. `a++` must produce the old value, and the parser gets it with arithmetic, as `(a += 1) - 1`:

```c
        /* a++ is (a += 1) - 1: the new value, minus what was added. */
        if (consume("++")) {
            n = new_sub(compound_assign(n, ND_ADD, new_num(1, loc), loc), new_num(1, loc), loc);
            continue;
```

For a pointer, `new_sub` scales the `1` back down, so `*p++` reads the element `p` pointed at before the increment, which is what `sum` in the pointer test relies on.

## sizeof

`sizeof` is computed while parsing, from the type alone; the operand is never evaluated, and the result is a constant:

```c
    if (consume("sizeof")) {
        if (equal("(") && is_typename(tok + 1)) {
            tok++;
            type_t *ty = declspec();
            while (consume("*")) {
                ty = pointer_to(ty);
            }
            ty = type_suffix(ty);
            skip(")");
            return new_num(ty->size, loc);
        }
        /* sizeof x does not evaluate x: only its type is needed. */
        node_t *n = unary();
        add_type(n);
        return new_num(n->type->size, loc);
```

So `sizeof(n = 5)` leaves `n` unchanged, as the `sizeof.c` test checks against the system compiler.
