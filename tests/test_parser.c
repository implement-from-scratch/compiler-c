/* Unit tests for src/parser.c: the shape and types of the tree. */
#include "arena.h"
#include "check.h"
#include "error.h"
#include "lexer.h"
#include "parser.h"

#include <string.h>

static obj_t *parse_text(const char *src)
{
    error_init("test.c", src);
    return parse(tokenize(src));
}

static obj_t *find(obj_t *prog, const char *name)
{
    for (obj_t *o = prog; o; o = o->next) {
        if (strcmp(o->name, name) == 0) {
            return o;
        }
    }
    return NULL;
}

/* The expression of the first statement of f's body that is not a
 * declaration (a declaration without initializers is an empty block). */
static node_t *first_expr(obj_t *f)
{
    node_t *s = f->body->body;
    while (s->kind == ND_BLOCK) {
        s = s->next;
    }
    CHECK(s->kind == ND_EXPR_STMT || s->kind == ND_RETURN);
    return s->lhs;
}

int main(void)
{
    /* Precedence: 1 + 2 * 3 is 1 + (2 * 3). */
    obj_t *prog = parse_text("int f() { return 1 + 2 * 3; }");
    node_t *n = first_expr(find(prog, "f"));
    CHECK(n->kind == ND_ADD && n->lhs->kind == ND_NUM && n->rhs->kind == ND_MUL);
    CHECK(n->type == ty_int);

    /* a > b is parsed as b < a; assignment groups to the right. */
    prog = parse_text("int f(int a, int b) { a = b = a > b; return 0; }");
    n = first_expr(find(prog, "f"));
    CHECK(n->kind == ND_ASSIGN && n->rhs->kind == ND_ASSIGN);
    node_t *cmp = n->rhs->rhs;
    CHECK(cmp->kind == ND_LT && cmp->lhs->var->name[0] == 'b' && cmp->rhs->var->name[0] == 'a');

    /* p + 1 for int *p adds 1 * 4; the result is a pointer. */
    prog = parse_text("int *f(int *p) { return p + 1; }");
    n = first_expr(find(prog, "f"));
    CHECK(n->kind == ND_ADD && n->type->kind == TY_PTR && n->type->base == ty_int);
    CHECK(n->rhs->kind == ND_MUL && n->rhs->rhs->kind == ND_NUM && n->rhs->rhs->val == 4);

    /* q - p for two int pointers is the byte difference divided by 4. */
    prog = parse_text("int f(int *p, int *q) { return q - p; }");
    n = first_expr(find(prog, "f"));
    CHECK(n->kind == ND_DIV && n->lhs->kind == ND_SUB && n->rhs->val == 4 && n->type == ty_int);

    /* a[i] is *(a + i); an int[3][4] row is 16 bytes. */
    prog = parse_text("int a[3][4]; int f(int i) { return a[i][1]; }");
    n = first_expr(find(prog, "f"));
    CHECK(n->kind == ND_DEREF && n->type == ty_int);
    node_t *row = n->lhs->lhs; /* *(a + i): an int[4] */
    CHECK(row->kind == ND_DEREF && row->type->kind == TY_ARRAY && row->type->array_len == 4);
    CHECK(row->lhs->rhs->rhs->val == 16);
    CHECK(find(prog, "a")->type->size == 48);

    /* sizeof is a constant; its operand is not evaluated. */
    prog = parse_text(
        "int f() { int x; char *p; return sizeof(x = 1) + sizeof p + sizeof(char[7]); }");
    n = first_expr(find(prog, "f"));
    CHECK(n->kind == ND_ADD && n->lhs->kind == ND_ADD);
    CHECK(n->lhs->lhs->val == 4 && n->lhs->rhs->val == 8 && n->rhs->val == 7);

    /* x += 2 becomes tmp = &x, *tmp = *tmp + 2. */
    prog = parse_text("int f() { int x = 0; x += 2; return x; }");
    node_t *stmt = find(prog, "f")->body->body->next; /* after the declaration */
    n = stmt->lhs;
    CHECK(n->kind == ND_COMMA && n->lhs->kind == ND_ASSIGN && n->lhs->rhs->kind == ND_ADDR);
    CHECK(n->rhs->kind == ND_ASSIGN && n->rhs->rhs->kind == ND_ADD);

    /* Scopes: the inner x is a different variable; break knows its loop. */
    prog = parse_text("int f() { int x = 1; { int x = 2; } while (x) { break; } return x; }");
    obj_t *f = find(prog, "f");
    int count = 0;
    for (obj_t *v = f->locals; v; v = v->next) {
        count += strcmp(v->name, "x") == 0;
    }
    CHECK(count == 2);
    node_t *loop = f->body->body->next->next;
    CHECK(loop->kind == ND_LOOP && loop->label > 0);
    CHECK(loop->body->body->kind == ND_BREAK && loop->body->body->label == loop->label);

    /* Prototypes, variadic functions, string literals, global initializers. */
    prog = parse_text("int printf(char *fmt, ...); char *s = \"hi\"; int g = -3;"
                      "int main() { printf(\"%d\", g); return 0; }");
    obj_t *pf = find(prog, "printf");
    CHECK(pf->is_function && !pf->is_definition && pf->type->variadic && pf->type->nparams == 1);
    CHECK(find(prog, "g")->has_init_value && find(prog, "g")->init_value == -3);
    CHECK(find(prog, "s")->init_label != NULL);
    obj_t *str = find(prog, find(prog, "s")->init_label);
    CHECK(str->is_string && str->type->size == 3 && strcmp(str->init_data, "hi") == 0);

    arena_free_all();
    printf("parser tests passed\n");
    return 0;
}
