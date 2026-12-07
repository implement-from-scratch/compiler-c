#ifndef PARSER_H
#define PARSER_H

#include "lexer.h"
#include "type.h"

#include <stdbool.h>

/*
 * The parser builds an abstract syntax tree (AST): one node_t per
 * operation or statement, with its operands as children. Each expression
 * node also gets its type, which the code generator needs to know how
 * many bytes to load and store. For "x = a[i] + 1" with int a[10]:
 *
 *            ASSIGN (int)
 *           /            \
 *      VAR x (int)      ADD (int)
 *                      /         \
 *               DEREF (int)     NUM 1
 *                   |
 *               ADD (int *)              a[i] is *(a + i), and the
 *              /           \             parser scales i by sizeof(int)
 *        VAR a (int[10])   MUL (int)
 *                         /       \
 *                    VAR i       NUM 4
 *
 * Names are resolved while parsing: every VAR node points at the obj_t of
 * the variable it names.
 */

#define MAX_PARAMS 6 /* a function defined here takes at most six parameters */
#define MAX_ARGS 32  /* a call passes at most this many arguments */

typedef struct node node_t;
typedef struct obj obj_t;

/* A variable or a function. */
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

typedef enum {
    /* Expressions. */
    ND_NUM,    /* integer constant: val */
    ND_VAR,    /* variable: var */
    ND_ADD,    /* lhs + rhs */
    ND_SUB,    /* lhs - rhs */
    ND_MUL,    /* lhs * rhs */
    ND_DIV,    /* lhs / rhs */
    ND_MOD,    /* lhs % rhs */
    ND_NEG,    /* -lhs */
    ND_EQ,     /* == */
    ND_NE,     /* != */
    ND_LT,     /* < (a > b is parsed as b < a) */
    ND_LE,     /* <= */
    ND_NOT,    /* !lhs */
    ND_LOGAND, /* && */
    ND_LOGOR,  /* || */
    ND_COND,   /* cond ? then : els */
    ND_COMMA,  /* lhs, rhs */
    ND_ASSIGN, /* lhs = rhs */
    ND_ADDR,   /* &lhs */
    ND_DEREF,  /* *lhs */
    ND_CALL,   /* func(args) */
    /* Statements. */
    ND_RETURN,    /* return lhs; (lhs may be NULL) */
    ND_IF,        /* if (cond) then else els */
    ND_LOOP,      /* for and while: init; cond; inc; body */
    ND_BREAK,     /* break out of loop number label */
    ND_CONTINUE,  /* continue loop number label */
    ND_BLOCK,     /* { body... } */
    ND_EXPR_STMT, /* lhs; */
} node_kind_t;

struct node {
    node_kind_t kind;
    node_t *next;    /* the next statement in a block, or argument */
    type_t *type;    /* expressions: set by add_type */
    const char *loc; /* for error messages */

    node_t *lhs;
    node_t *rhs;

    node_t *cond; /* ND_IF, ND_COND, ND_LOOP */
    node_t *then;
    node_t *els;
    node_t *init; /* ND_LOOP */
    node_t *inc;
    node_t *body; /* ND_BLOCK: first statement; ND_LOOP: the body */
    int label;    /* ND_LOOP, ND_BREAK, ND_CONTINUE: which loop */

    obj_t *var;   /* ND_VAR */
    long val;     /* ND_NUM */
    obj_t *func;  /* ND_CALL: the function called */
    node_t *args; /* ND_CALL */
    int nargs;
};

/* Parses a whole program. Returns its globals and functions, linked
 * through next. Exits with an error message on invalid input. */
obj_t *parse(token_t *tokens);

/* Gives node and its operands their types, checking that the operation is
 * allowed on them. */
void add_type(node_t *node);

#endif /* PARSER_H */
