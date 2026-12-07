# Chapter 03: Grammar and Parsing

The parser turns the flat list of tokens into a tree that shows how the program is put together. In `1 + 2 * 3` the tokens are in a row, but the meaning is a tree: the `+` has `1` and the product `2 * 3` as its operands.

## A grammar

The shape of valid programs is described by a grammar: rules that say what each construct is made of. For expressions, `cmini` follows C's:

```text
expr        = assign ("," expr)?
assign      = conditional (("=" | "+=" | "-=" | "*=" | "/=" | "%=") assign)?
conditional = logor ("?" expr ":" conditional)?
logor       = logand ("||" logand)*
logand      = equality ("&&" equality)*
equality    = relational (("==" | "!=") relational)*
relational  = add (("<" | "<=" | ">" | ">=") add)*
add         = mul (("+" | "-") mul)*
mul         = unary (("*" | "/" | "%") unary)*
unary       = ("+" | "-" | "!" | "&" | "*" | "++" | "--") unary
            | "sizeof" "(" type ")" | "sizeof" unary | postfix
postfix     = primary ("[" expr "]" | "++" | "--")*
primary     = "(" expr ")" | number | string | name | name "(" args ")"
```

Each rule names the rule for the next tighter level of operators. That nesting *is* the precedence table: `*` binds tighter than `+` because a `mul` is a part of an `add`, never the other way round. To parse `1 + 2 * 3`, `add` asks `mul` for its first operand and gets `1` (there is no `*` after it), sees `+`, and asks `mul` again, which reads `2 * 3` whole.

## Recursive descent

Each rule becomes one function, and the function's code follows the rule's shape. A rule with `( ... )*`, an operator repeated any number of times, becomes a loop:

```c
static node_t *add(void)
{
    node_t *n = mul();
    for (;;) {
        const char *loc = tok->loc;
        if (consume("+")) {
            n = new_add(n, mul(), loc);
        } else if (consume("-")) {
            n = new_sub(n, mul(), loc);
        } else {
            return n;
        }
    }
}
```

The loop also decides associativity. Each new operand is combined with the tree built so far, so `10 - 4 - 3` becomes `(10 - 4) - 3`, as it must. Assignment is the opposite: `a = b = 1` means `a = (b = 1)`, so `assign` calls itself for its right side instead of looping:

```c
static node_t *assign(void);
static node_t *unary(void);

static node_t *funcall(void)
{
    const char *loc = tok->loc;
    obj_t *fn = find_var(tok);
    if (fn == NULL) {
        error_at(loc, "call to undeclared function '%.*s'", tok->len, tok->loc);
    }
    if (!fn->is_function) {
        error_at(loc, "'%s' is not a function", fn->name);
    }
    tok += 2; /* the name and "(" */
    node_t head = {0};
    node_t *cur = &head;
    int nargs = 0;
    while (!consume(")")) {
        if (nargs > 0) {
            skip(",");
        }
        node_t *arg = assign();
        add_type(arg);
        check_scalar(arg);
        cur = cur->next = arg;
        nargs++;
    }
    const type_t *ft = fn->type;
    if (nargs > MAX_ARGS) {
        error_at(loc, "more than %d arguments are not supported", MAX_ARGS);
    }
    if (nargs < ft->nparams || (nargs > ft->nparams && !ft->variadic)) {
        error_at(loc,
                 "'%s' takes %s%d argument%s, not %d",
                 fn->name,
                 ft->variadic ? "at least " : "",
                 ft->nparams,
                 ft->nparams == 1 ? "" : "s",
                 nargs);
    }
    node_t *n = new_node(ND_CALL, loc);
    n->func = fn;
    n->args = head.next;
    n->nargs = nargs;
    n->type = ft->ret;
    return n;
}

/* primary = "(" expr ")" | number | string | name | name "(" args ")" */
static node_t *primary(void)
{
    const char *loc = tok->loc;
    if (consume("(")) {
        node_t *n = expr();
        skip(")");
        return n;
    }
    if (tok->kind == TK_NUM) {
        node_t *n = new_num(tok->value, loc);
        tok++;
        return n;
    }
    if (tok->kind == TK_STR) {
        obj_t *s = new_string(tok);
        tok++;
        return new_var_node(s, loc);
    }
    if (tok->kind == TK_IDENT) {
        if (token_is(tok + 1, "(")) {
            return funcall();
        }
        obj_t *var = find_var(tok);
        if (var == NULL) {
            error_at(loc, "undeclared variable '%.*s'", tok->len, tok->loc);
        }
        if (var->is_function) {
            error_at(loc, "'%s' is a function; call it with ()", var->name);
        }
        tok++;
        return new_var_node(var, loc);
    }
    error_at(loc, "expected an expression");
}

/* postfix = primary ("[" expr "]" | "++" | "--")* */
static node_t *postfix(void)
{
    node_t *n = primary();
    for (;;) {
        const char *loc = tok->loc;
        if (consume("[")) {
            node_t *index = expr();
            skip("]");
            n = new_unary(ND_DEREF, new_add(n, index, loc), loc); /* a[i] is *(a + i) */
            continue;
        }
        /* a++ is (a += 1) - 1: the new value, minus what was added. */
        if (consume("++")) {
            n = new_sub(compound_assign(n, ND_ADD, new_num(1, loc), loc), new_num(1, loc), loc);
            continue;
        }
        if (consume("--")) {
            n = new_add(compound_assign(n, ND_SUB, new_num(1, loc), loc), new_num(1, loc), loc);
            continue;
        }
        return n;
    }
}

/* unary = ("+" | "-" | "!" | "&" | "*" | "++" | "--") unary
 *       | "sizeof" "(" type ")" | "sizeof" unary | postfix */
static node_t *unary(void)
{
    const char *loc = tok->loc;
    if (consume("+")) {
        return unary();
    }
    if (consume("-")) {
        return new_unary(ND_NEG, unary(), loc);
    }
    if (consume("!")) {
        return new_unary(ND_NOT, unary(), loc);
    }
    if (consume("&")) {
        return new_unary(ND_ADDR, unary(), loc);
    }
    if (consume("*")) {
        return new_unary(ND_DEREF, unary(), loc);
    }
    if (consume("++")) {
        return compound_assign(unary(), ND_ADD, new_num(1, loc), loc);
    }
    if (consume("--")) {
        return compound_assign(unary(), ND_SUB, new_num(1, loc), loc);
    }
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
    }
    return postfix();
}

static node_t *mul(void)
{
    node_t *n = unary();
    for (;;) {
        const char *loc = tok->loc;
        if (consume("*")) {
            n = new_binary(ND_MUL, n, unary(), loc);
        } else if (consume("/")) {
            n = new_binary(ND_DIV, n, unary(), loc);
        } else if (consume("%")) {
            n = new_binary(ND_MOD, n, unary(), loc);
        } else {
            return n;
        }
    }
}

static node_t *add(void)
{
    node_t *n = mul();
    for (;;) {
        const char *loc = tok->loc;
        if (consume("+")) {
            n = new_add(n, mul(), loc);
        } else if (consume("-")) {
            n = new_sub(n, mul(), loc);
        } else {
            return n;
        }
    }
}

static node_t *relational(void)
{
    node_t *n = add();
    for (;;) {
        const char *loc = tok->loc;
        if (consume("<")) {
            n = new_binary(ND_LT, n, add(), loc);
        } else if (consume("<=")) {
            n = new_binary(ND_LE, n, add(), loc);
        } else if (consume(">")) {
            n = new_binary(ND_LT, add(), n, loc); /* a > b is b < a */
        } else if (consume(">=")) {
            n = new_binary(ND_LE, add(), n, loc);
        } else {
            return n;
        }
    }
}

static node_t *equality(void)
{
    node_t *n = relational();
    for (;;) {
        const char *loc = tok->loc;
        if (consume("==")) {
            n = new_binary(ND_EQ, n, relational(), loc);
        } else if (consume("!=")) {
            n = new_binary(ND_NE, n, relational(), loc);
        } else {
            return n;
        }
    }
}

static node_t *logand(void)
{
    node_t *n = equality();
    while (equal("&&")) {
        const char *loc = tok->loc;
        tok++;
        n = new_binary(ND_LOGAND, n, equality(), loc);
    }
    return n;
}

static node_t *logor(void)
{
    node_t *n = logand();
    while (equal("||")) {
        const char *loc = tok->loc;
        tok++;
        n = new_binary(ND_LOGOR, n, logand(), loc);
    }
    return n;
}

/* conditional = logor ("?" expr ":" conditional)? */
static node_t *conditional(void)
{
    node_t *c = logor();
    if (!equal("?")) {
        return c;
    }
    node_t *n = new_node(ND_COND, tok->loc);
    tok++;
    n->cond = c;
    n->then = expr();
    skip(":");
    n->els = conditional();
    return n;
}

/* assign = conditional (("=" | "+=" | "-=" | "*=" | "/=" | "%=") assign)?
 * Assignment groups to the right: a = b = 1 is a = (b = 1). */
static node_t *assign(void)
{
    node_t *n = conditional();
    const char *loc = tok->loc;
    if (consume("=")) {
        return new_binary(ND_ASSIGN, n, assign(), loc);
```

This style is called *recursive descent*. It needs no parser generator, it gives precise error messages, and it is what GCC and Clang use for C.

## Tokens

The parser holds one pointer, `tok`, to the next token. Three helpers do most of the work:

```c
static bool equal(const char *s)
{
    return token_is(tok, s);
}
```

```c
static void skip(const char *s)
{
    if (!equal(s)) {
        error_at(tok->loc, "expected '%s'", s);
    }
    tok++;
}
```

```c
static bool consume(const char *s)
{
    if (equal(s)) {
        tok++;
        return true;
    }
    return false;
}
```

`skip` is where most syntax errors come from: the parser knows what must come next, and if it is not there, says so. For a missing semicolon it points at the token that came instead, usually at the start of the next line. GCC and Clang point just after the previous token, which is often more helpful; the previous token is `tok[-1]`, so that would be a small change.

## Building nodes

Each operation becomes a `node_t`. The kinds of node are listed in `include/parser.h`; a binary operation has `lhs` and `rhs`, a statement uses `cond`, `then`, `els`, and so on. One trick saves a node kind: there is no "greater than" node. `a > b` is built as `b < a`:

```c
        } else if (consume(">")) {
            n = new_binary(ND_LT, add(), n, loc); /* a > b is b < a */
        } else if (consume(">=")) {
            n = new_binary(ND_LE, add(), n, loc);
```

That means the code generator has two fewer cases. The operands are swapped, so they are evaluated in a different order; C does not specify that order, which is why the test programs never depend on it.

## Statements and blocks

Statements follow the same pattern. Each begins with a keyword or a brace that says what it is, so `stmt` looks at the first token and dispatches:

```c
    if (consume("if")) {
        node_t *n = new_node(ND_IF, loc);
        skip("(");
        n->cond = expr();
        skip(")");
        n->then = stmt();
        if (consume("else")) {
            n->els = stmt();
        }
        return n;
```

`while` and `for` both become one node kind, `ND_LOOP`, with an optional initializer, condition, and increment: a `while` loop is a `for` loop without the first and last part. Every loop gets a number, and `break` and `continue` record the number of the innermost loop around them, which tells the code generator where to jump. Outside any loop, they are an error:

```c
static node_t *loop_body(node_t *loop)
{
    int outer = g_loop;
    loop->label = ++g_loop_count;
    g_loop = loop->label;
    node_t *body = stmt();
    g_loop = outer;
    return body;
}
```

## Declarations or statements?

Inside a block, a line can be a declaration (`int x = 1;`) or a statement (`x = 1;`). The first token tells them apart: a declaration starts with a type name. That is easy in `cmini`, with three type names. In full C it is famously hard, because `typedef` creates new type names: whether `T * x;` declares a pointer or multiplies two variables depends on what `T` is, so a C parser must keep track of typedefs while it parses.

A declaration with an initializer becomes an assignment statement, so `int x = 1;` is a declaration of `x` followed by `x = 1;`. The variable is in scope from its declarator on, as C requires, so even `int x = x;` refers to the new `x` (and reads garbage, as in C).
