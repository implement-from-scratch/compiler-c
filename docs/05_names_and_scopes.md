# Chapter 05: Names and Scopes

A name in C means different things in different places. The `x` in

```c example
int x = 1;
int main()
{
    int x = 2;
    {
        int x = 3;
    }
    return x;
}
```

is three different variables, and `return x` returns 2. The parser resolves every name to the variable it means while it parses, so that each `ND_VAR` node points straight at its variable's `obj_t`.

## Variables and functions

`obj_t` describes anything with a name at run time: a local variable, a global, a function, or a string literal:

```c
struct obj {
    obj_t *next;
    char *name;
    type_t *type;
    const char *loc;
    bool is_local;
    int offset; /* local: its address is offset(%rbp) */

    /* Globals. */
    bool is_function;
    bool is_string;  /* an anonymous string literal */
    char *init_data; /* string bytes, for strings and char arrays */
    bool has_init_value;
    long init_value;  /* int or char: its initial value */
    char *init_label; /* char * initialized with a string: that string's label */

    /* Functions. */
    bool is_definition; /* has a body (else a prototype) */
    obj_t **params;     /* type->nparams of them, in order */
    obj_t *locals;      /* every local, parameters included */
    node_t *body;
    int stack_size;
};
```

A local's `offset` is its place in the function's stack frame, assigned by the code generator ([Functions and Calls](./10_functions_and_calls.md)). A global is reached by its name, which becomes a label in the assembly.

## A stack of scopes

Each `{` opens a scope and each `}` closes it. Scopes are a linked list, innermost first, and a lookup walks outwards:

```c
static obj_t *find_var(const token_t *t)
{
    for (const scope_t *s = g_scope; s; s = s->next) {
        obj_t *v = find_in(s, t->loc, t->len);
        if (v) {
            return v;
        }
    }
    return NULL;
}
```

So an inner `x` is found before an outer one, and when its block ends, the scope is dropped and the outer `x` is visible again. The outermost scope holds the globals and functions.

Declaring a name checks only the innermost scope. Shadowing an outer variable is allowed; declaring the same name twice in one block is not:

```c
static void declare(obj_t *var)
{
    if (var->name[0] != '\0' && find_in(g_scope, var->name, (int)strlen(var->name))) {
        error_at(var->loc, "redefinition of '%s'", var->name);
    }
    scope_var_t *sv = arena_alloc(sizeof(*sv));
    sv->var = var;
    sv->next = g_scope->vars;
    g_scope->vars = sv;
}
```

The variable itself outlives its scope. A local is also kept on the function's list of locals, which the code generator uses to lay out the stack frame; two variables named `x` in different blocks get different places.

A function's parameters are declared in the scope of its body, as C requires, so `int f(int a) { int a; }` is a redefinition. `for (int i = 0; ...)` opens a scope around the whole loop, so `i` exists only inside it.

## String literals

A string literal is an anonymous global array of `char`. Each gets a made-up name that the assembler accepts but no C program can write:

```c
/* A string literal becomes an anonymous global array of char. */
static obj_t *new_string(const token_t *t)
{
    char name[32];
    snprintf(name, sizeof(name), ".L.str.%d", g_string_count++);
    obj_t *s = arena_alloc(sizeof(*s));
    s->name = arena_strndup(name, strlen(name));
    s->type = array_of(ty_char, t->str_len);
    s->loc = t->loc;
    s->is_string = true;
    s->init_data = t->str;
    s->next = g_globals;
    g_globals = s;
    return s;
}
```

The literal in an expression is then an `ND_VAR` node for that array, so `"abc"[1]` and `puts("hi")` need no special code anywhere else: they are indexing an array and passing an array (that is, its address) to a function.

## Globals and initializers

A global's initial value must be known before the program runs, because it is written into the executable's data section. So a global initializer must be a constant:

```c
    bool negative = consume("-");
    if (tok->kind != TK_NUM || !is_integer(ty)) {
        error_at(tok->loc, "a global can only be initialized with a constant");
    }
    var->has_init_value = true;
    var->init_value = negative ? -tok->value : tok->value;
    tok++;
```

A `char *` initialized with a string points at a string literal (`.quad .L.str.3`); a `char` array initialized with a string holds the bytes themselves, and `char s[] = "abc"` takes its size, 4, from the string.

## Functions and prototypes

Functions live in the outermost scope with the globals. A prototype declares a function without a body, which is how a program tells `cmini` about `printf`; a definition may come after a prototype, but the two must agree:

```c
    if (fn != NULL) {
        if (!fn->is_function) {
            error_at(loc, "redefinition of '%s'", name);
        }
        if (fn->type->nparams != ty->nparams || fn->type->variadic != ty->variadic ||
            fn->type->ret->kind != ty->ret->kind) {
            error_at(loc, "'%s' declared differently before", name);
        }
        if (fn->is_definition && equal("{")) {
            error_at(loc, "redefinition of function '%s'", name);
        }
        fn->type = ty;
```

A function's name is declared before its body is parsed, so a function can call itself, which the recursive test programs (`fib`, `ackermann`, `quicksort`, the eight queens) need.
