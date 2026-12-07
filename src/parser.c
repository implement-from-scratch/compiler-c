#include "parser.h"

#include "arena.h"
#include "error.h"

#include <stdio.h>
#include <string.h>

#define MAX_PARAMS 6 /* arguments are passed in six registers */

static token_t *tok; /* the next token to parse */

static obj_t *g_globals;   /* file-scope objects, newest first */
static obj_t *g_locals;    /* the current function's locals, newest first */
static type_t *g_return;   /* the current function's return type */
static int g_loop;         /* the innermost loop's label, 0 outside loops */
static int g_loop_count;   /* labels handed out so far */
static int g_string_count; /* string literals so far */

/* The names of the parameters in the last function declarator parsed. */
static char *g_param_names[MAX_PARAMS];
static const char *g_param_locs[MAX_PARAMS];

/* ---- scopes ---------------------------------------------------------------- */

/*
 * Each block opens a scope; a name is looked up from the innermost scope
 * outwards, so an inner "int x" hides an outer one:
 *
 *   g_scope -> { locals of this block } -> { enclosing block } -> ... -> { globals }
 */
typedef struct scope_var {
    struct scope_var *next;
    obj_t *var;
} scope_var_t;

typedef struct scope {
    struct scope *next;
    scope_var_t *vars;
} scope_t;

static scope_t *g_scope;

static void enter_scope(void)
{
    scope_t *s = arena_alloc(sizeof(*s));
    s->next = g_scope;
    g_scope = s;
}

static void leave_scope(void)
{
    g_scope = g_scope->next;
}

static obj_t *find_in(const scope_t *s, const char *name, int len)
{
    for (const scope_var_t *v = s->vars; v; v = v->next) {
        if ((int)strlen(v->var->name) == len && strncmp(v->var->name, name, (size_t)len) == 0) {
            return v->var;
        }
    }
    return NULL;
}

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

static obj_t *new_local(char *name, type_t *ty, const char *loc)
{
    obj_t *var = arena_alloc(sizeof(*var));
    var->name = name;
    var->type = ty;
    var->loc = loc;
    var->is_local = true;
    declare(var);
    var->next = g_locals;
    g_locals = var;
    return var;
}

static obj_t *new_global(char *name, type_t *ty, const char *loc)
{
    obj_t *var = arena_alloc(sizeof(*var));
    var->name = name;
    var->type = ty;
    var->loc = loc;
    declare(var);
    var->next = g_globals;
    g_globals = var;
    return var;
}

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

/* ---- tokens ---------------------------------------------------------------- */

static bool equal(const char *s)
{
    return token_is(tok, s);
}

static void skip(const char *s)
{
    if (!equal(s)) {
        error_at(tok->loc, "expected '%s'", s);
    }
    tok++;
}

static bool consume(const char *s)
{
    if (equal(s)) {
        tok++;
        return true;
    }
    return false;
}

static char *get_ident(void)
{
    if (tok->kind != TK_IDENT) {
        error_at(tok->loc, "expected a name");
    }
    char *name = arena_strndup(tok->loc, (size_t)tok->len);
    tok++;
    return name;
}

/* ---- nodes ----------------------------------------------------------------- */

static node_t *new_node(node_kind_t kind, const char *loc)
{
    node_t *n = arena_alloc(sizeof(*n));
    n->kind = kind;
    n->loc = loc;
    return n;
}

static node_t *new_unary(node_kind_t kind, node_t *lhs, const char *loc)
{
    node_t *n = new_node(kind, loc);
    n->lhs = lhs;
    return n;
}

static node_t *new_binary(node_kind_t kind, node_t *lhs, node_t *rhs, const char *loc)
{
    node_t *n = new_node(kind, loc);
    n->lhs = lhs;
    n->rhs = rhs;
    return n;
}

static node_t *new_num(long val, const char *loc)
{
    node_t *n = new_node(ND_NUM, loc);
    n->val = val;
    return n;
}

static node_t *new_var_node(obj_t *var, const char *loc)
{
    node_t *n = new_node(ND_VAR, loc);
    n->var = var;
    return n;
}

/* ---- types ----------------------------------------------------------------- */

static void type_error(const char *loc, const char *what, const type_t *t)
{
    char name[128];
    type_name(t, name, sizeof(name));
    error_at(loc, "%s (type %s)", what, name);
}

static bool is_scalar(const type_t *t)
{
    return is_integer(t) || is_pointer_like(t);
}

static void check_scalar(const node_t *n)
{
    if (!is_scalar(n->type)) {
        type_error(n->loc, "expected a number or a pointer", n->type);
    }
}

static void check_integer(const node_t *n)
{
    if (!is_integer(n->type)) {
        type_error(n->loc, "expected an integer", n->type);
    }
}

/* Whether n names a place that can be assigned to. */
static bool is_lvalue(const node_t *n)
{
    return (n->kind == ND_VAR && !n->var->is_function) || n->kind == ND_DEREF;
}

void add_type(node_t *n)
{
    if (n == NULL || n->type != NULL) {
        return;
    }
    add_type(n->lhs);
    add_type(n->rhs);
    add_type(n->cond);
    add_type(n->then);
    add_type(n->els);
    add_type(n->init);
    add_type(n->inc);
    for (node_t *b = n->body; b; b = b->next) {
        add_type(b);
    }
    for (node_t *a = n->args; a; a = a->next) {
        add_type(a);
    }

    switch (n->kind) {
        case ND_NUM:
            n->type = ty_int;
            return;
        case ND_VAR:
            n->type = n->var->type;
            return;
        case ND_ADD:
        case ND_SUB:
            /* Pointer arithmetic was already scaled by new_add/new_sub. */
            if (is_pointer_like(n->lhs->type)) {
                n->type = pointer_to(n->lhs->type->base);
                return;
            }
            check_integer(n->lhs);
            check_integer(n->rhs);
            n->type = ty_int;
            return;
        case ND_MUL:
        case ND_DIV:
        case ND_MOD:
            check_integer(n->lhs);
            check_integer(n->rhs);
            n->type = ty_int;
            return;
        case ND_NEG:
            check_integer(n->lhs);
            n->type = ty_int;
            return;
        case ND_EQ:
        case ND_NE:
        case ND_LT:
        case ND_LE:
        case ND_LOGAND:
        case ND_LOGOR:
            check_scalar(n->lhs);
            check_scalar(n->rhs);
            n->type = ty_int;
            return;
        case ND_NOT:
            check_scalar(n->lhs);
            n->type = ty_int;
            return;
        case ND_COND:
            check_scalar(n->cond);
            n->type =
                n->then->type->kind == TY_ARRAY ? pointer_to(n->then->type->base) : n->then->type;
            return;
        case ND_COMMA:
            n->type = n->rhs->type;
            return;
        case ND_ASSIGN:
            if (!is_lvalue(n->lhs) || n->lhs->type->kind == TY_ARRAY) {
                error_at(n->lhs->loc, "cannot assign to this expression");
            }
            check_scalar(n->rhs);
            n->type = n->lhs->type;
            return;
        case ND_ADDR:
            if (!is_lvalue(n->lhs)) {
                error_at(n->lhs->loc, "cannot take the address of this expression");
            }
            n->type = pointer_to(n->lhs->type);
            return;
        case ND_DEREF:
            if (!is_pointer_like(n->lhs->type)) {
                type_error(n->loc, "cannot dereference this", n->lhs->type);
            }
            if (n->lhs->type->base->kind == TY_VOID) {
                error_at(n->loc, "cannot dereference a void pointer");
            }
            n->type = n->lhs->type->base;
            return;
        default:
            return; /* statements have no type; ND_CALL's is set when parsed */
    }
}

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

/* p - n is scaled like p + n; p - q is the number of elements between
 * them, so the byte difference is divided by the element size. */
static node_t *new_sub(node_t *lhs, node_t *rhs, const char *loc)
{
    add_type(lhs);
    add_type(rhs);
    if (is_integer(lhs->type) && is_integer(rhs->type)) {
        return new_binary(ND_SUB, lhs, rhs, loc);
    }
    if (!is_pointer_like(lhs->type)) {
        error_at(loc, "cannot subtract a pointer from a number");
    }
    if (lhs->type->base->size == 0) {
        error_at(loc, "arithmetic on a pointer to void");
    }
    int size = lhs->type->base->size;
    if (is_integer(rhs->type)) {
        rhs = new_binary(ND_MUL, rhs, new_num(size, loc), loc);
        return new_binary(ND_SUB, lhs, rhs, loc);
    }
    check_scalar(rhs);
    node_t *bytes = new_binary(ND_SUB, lhs, rhs, loc);
    bytes->type = ty_int;
    return new_binary(ND_DIV, bytes, new_num(size, loc), loc);
}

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

/* ---- declarations ---------------------------------------------------------- */

static bool is_typename(const token_t *t)
{
    return token_is(t, "int") || token_is(t, "char") || token_is(t, "void");
}

static type_t *declspec(void)
{
    if (consume("int")) {
        return ty_int;
    }
    if (consume("char")) {
        return ty_char;
    }
    if (consume("void")) {
        return ty_void;
    }
    error_at(tok->loc, "expected a type");
}

static type_t *declarator(type_t *ty, char **name, const char **loc, bool abstract);

/* After "(": the parameter list of a function declarator. */
static type_t *func_params(type_t *ret)
{
    type_t *fn = func_type(ret);
    fn->params = arena_alloc(sizeof(type_t *) * MAX_PARAMS);
    if (equal("void") && token_is(tok + 1, ")")) {
        tok += 2;
        return fn;
    }
    if (consume(")")) {
        return fn;
    }
    for (;;) {
        if (consume("...")) {
            fn->variadic = true;
            skip(")");
            return fn;
        }
        if (fn->nparams == MAX_PARAMS) {
            error_at(tok->loc, "more than %d parameters are not supported", MAX_PARAMS);
        }
        char *name;
        const char *loc = tok->loc;
        type_t *ty = declarator(declspec(), &name, &loc, true);
        if (ty->kind == TY_ARRAY) {
            ty = pointer_to(ty->base); /* "int a[]" as a parameter is "int *a" */
        }
        if (ty->kind == TY_VOID || ty->kind == TY_FUNC) {
            type_error(loc, "invalid parameter", ty);
        }
        g_param_names[fn->nparams] = name;
        g_param_locs[fn->nparams] = loc;
        fn->params[fn->nparams++] = ty;
        if (consume(")")) {
            return fn;
        }
        skip(",");
    }
}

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

/* ---- expressions ----------------------------------------------------------- */

static node_t *expr(void);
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
    if (nargs > MAX_PARAMS) {
        error_at(loc, "more than %d arguments are not supported", MAX_PARAMS);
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
    }
    if (consume("+=")) {
        return compound_assign(n, ND_ADD, assign(), loc);
    }
    if (consume("-=")) {
        return compound_assign(n, ND_SUB, assign(), loc);
    }
    if (consume("*=")) {
        return compound_assign(n, ND_MUL, assign(), loc);
    }
    if (consume("/=")) {
        return compound_assign(n, ND_DIV, assign(), loc);
    }
    if (consume("%=")) {
        return compound_assign(n, ND_MOD, assign(), loc);
    }
    return n;
}

/* expr = assign ("," expr)? */
static node_t *expr(void)
{
    node_t *n = assign();
    if (equal(",")) {
        const char *loc = tok->loc;
        tok++;
        return new_binary(ND_COMMA, n, expr(), loc);
    }
    return n;
}

/* ---- statements ------------------------------------------------------------ */

static node_t *stmt(void);
static node_t *compound_stmt(const char *loc);

/* A local declaration: "int x = 1, *p;". Initializers become assignments. */
static node_t *declaration(void)
{
    const char *start = tok->loc;
    type_t *base = declspec();
    node_t head = {0};
    node_t *cur = &head;
    for (;;) {
        char *name;
        const char *loc;
        type_t *ty = declarator(base, &name, &loc, false);
        if (ty->kind == TY_VOID) {
            error_at(loc, "variable '%s' declared void", name);
        }
        if (ty->kind == TY_FUNC) {
            error_at(loc, "functions must be declared outside functions");
        }
        if (ty->kind == TY_ARRAY && ty->array_len < 0) {
            error_at(loc, "array '%s' needs a size", name);
        }
        obj_t *var = new_local(name, ty, loc);
        if (equal("=")) {
            const char *eq = tok->loc;
            tok++;
            if (ty->kind == TY_ARRAY) {
                error_at(eq, "local arrays cannot be initialized");
            }
            node_t *n = new_binary(ND_ASSIGN, new_var_node(var, loc), assign(), eq);
            cur = cur->next = new_unary(ND_EXPR_STMT, n, eq);
        }
        if (!consume(",")) {
            break;
        }
    }
    skip(";");
    node_t *block = new_node(ND_BLOCK, start);
    block->body = head.next;
    return block;
}

static node_t *expr_stmt(void)
{
    const char *loc = tok->loc;
    if (consume(";")) {
        return new_node(ND_BLOCK, loc); /* the empty statement */
    }
    node_t *n = new_unary(ND_EXPR_STMT, expr(), loc);
    skip(";");
    return n;
}

static node_t *loop_body(node_t *loop)
{
    int outer = g_loop;
    loop->label = ++g_loop_count;
    g_loop = loop->label;
    node_t *body = stmt();
    g_loop = outer;
    return body;
}

static node_t *stmt(void)
{
    const char *loc = tok->loc;
    if (consume("return")) {
        node_t *n = new_node(ND_RETURN, loc);
        if (!consume(";")) {
            n->lhs = expr();
            skip(";");
            add_type(n->lhs);
            if (g_return->kind == TY_VOID) {
                error_at(n->lhs->loc, "a void function cannot return a value");
            }
            check_scalar(n->lhs);
        } else if (g_return->kind != TY_VOID) {
            error_at(loc, "return needs a value here");
        }
        return n;
    }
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
    }
    if (consume("while")) {
        node_t *n = new_node(ND_LOOP, loc);
        skip("(");
        n->cond = expr();
        skip(")");
        n->body = loop_body(n);
        return n;
    }
    if (consume("for")) {
        node_t *n = new_node(ND_LOOP, loc);
        skip("(");
        enter_scope(); /* a variable declared here belongs to the loop */
        n->init = is_typename(tok) ? declaration() : expr_stmt();
        if (!equal(";")) {
            n->cond = expr();
        }
        skip(";");
        if (!equal(")")) {
            n->inc = expr();
        }
        skip(")");
        n->body = loop_body(n);
        leave_scope();
        return n;
    }
    if (equal("break") || equal("continue")) {
        node_t *n = new_node(equal("break") ? ND_BREAK : ND_CONTINUE, loc);
        if (g_loop == 0) {
            error_at(loc, "'%.*s' outside a loop", tok->len, tok->loc);
        }
        tok++;
        n->label = g_loop;
        skip(";");
        return n;
    }
    if (consume("{")) {
        enter_scope();
        node_t *n = compound_stmt(loc);
        leave_scope();
        return n;
    }
    return expr_stmt();
}

/* The statements of a block, after "{", up to and including "}". The
 * caller opens the scope (a function body shares its parameters'). */
static node_t *compound_stmt(const char *loc)
{
    node_t head = {0};
    node_t *cur = &head;
    while (!consume("}")) {
        if (tok->kind == TK_EOF) {
            error_at(loc, "this '{' is never closed");
        }
        cur = cur->next = is_typename(tok) ? declaration() : stmt();
        add_type(cur);
    }
    node_t *n = new_node(ND_BLOCK, loc);
    n->body = head.next;
    return n;
}

/* ---- top level ------------------------------------------------------------- */

static void function(type_t *ty, char *name, const char *loc)
{
    obj_t *fn = find_in(g_scope, name, (int)strlen(name));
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
    } else {
        fn = new_global(name, ty, loc);
        fn->is_function = true;
    }
    if (consume(";")) {
        return; /* a prototype */
    }
    const char *body_loc = tok->loc;
    skip("{");
    fn->is_definition = true;
    g_locals = NULL;
    g_return = ty->ret;
    enter_scope();
    fn->params = arena_alloc(sizeof(obj_t *) * MAX_PARAMS);
    for (int i = 0; i < ty->nparams; i++) {
        if (g_param_names[i] == NULL) {
            error_at(g_param_locs[i], "parameter %d of '%s' needs a name", i + 1, name);
        }
        fn->params[i] = new_local(g_param_names[i], ty->params[i], g_param_locs[i]);
    }
    fn->body = compound_stmt(body_loc);
    leave_scope();
    fn->locals = g_locals;
}

static void global_initializer(obj_t *var)
{
    type_t *ty = var->type;
    if (tok->kind == TK_STR) {
        if (ty->kind == TY_PTR && ty->base->kind == TY_CHAR) {
            var->init_label = new_string(tok)->name;
        } else if (ty->kind == TY_ARRAY && ty->base->kind == TY_CHAR) {
            if (ty->array_len < 0) {
                var->type = array_of(ty_char, tok->str_len);
            } else if (ty->array_len < tok->str_len - 1) {
                error_at(tok->loc, "string too long for char[%d]", ty->array_len);
            }
            var->init_data = arena_alloc((size_t)var->type->size);
            int n = tok->str_len < var->type->size ? tok->str_len : var->type->size;
            memcpy(var->init_data, tok->str, (size_t)n);
        } else {
            type_error(tok->loc, "a string cannot initialize this", ty);
        }
        tok++;
        return;
    }
    bool negative = consume("-");
    if (tok->kind != TK_NUM || !is_integer(ty)) {
        error_at(tok->loc, "a global can only be initialized with a constant");
    }
    var->has_init_value = true;
    var->init_value = negative ? -tok->value : tok->value;
    tok++;
}

static void global_variables(type_t *base, type_t *ty, char *name, const char *loc)
{
    for (;;) {
        if (ty->kind == TY_VOID) {
            error_at(loc, "variable '%s' declared void", name);
        }
        obj_t *var = new_global(name, ty, loc);
        if (consume("=")) {
            global_initializer(var);
        }
        if (var->type->kind == TY_ARRAY && var->type->array_len < 0) {
            error_at(loc, "array '%s' needs a size", name);
        }
        if (!consume(",")) {
            skip(";");
            return;
        }
        ty = declarator(base, &name, &loc, false);
        if (ty->kind == TY_FUNC) {
            error_at(loc, "declare functions on their own");
        }
    }
}

obj_t *parse(token_t *tokens)
{
    tok = tokens;
    g_globals = NULL;
    g_scope = NULL;
    enter_scope(); /* file scope */
    while (tok->kind != TK_EOF) {
        type_t *base = declspec();
        char *name;
        const char *loc;
        type_t *ty = declarator(base, &name, &loc, false);
        if (ty->kind == TY_FUNC) {
            function(ty, name, loc);
        } else {
            global_variables(base, ty, name, loc);
        }
    }
    /* Back into source order. */
    obj_t *list = NULL;
    while (g_globals) {
        obj_t *next = g_globals->next;
        g_globals->next = list;
        list = g_globals;
        g_globals = next;
    }
    return list;
}
