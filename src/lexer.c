#include "lexer.h"

#include "arena.h"
#include "error.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static const char *const KEYWORDS[] = {
    "int",
    "char",
    "void",
    "return",
    "if",
    "else",
    "while",
    "for",
    "break",
    "continue",
    "sizeof",
};

/* Longest first, so that "<=" is found before "<". */
static const char *const PUNCTS[] = {
    "...", "==", "!=", "<=", ">=", "&&", "||", "++", "--", "+=", "-=", "*=",
    "/=",  "%=", "+",  "-",  "*",  "/",  "%",  "(",  ")",  "{",  "}",  "[",
    "]",   ";",  ",",  "<",  ">",  "=",  "&",  "!",  "?",  ":",
};

bool token_is(const token_t *t, const char *s)
{
    return (t->kind == TK_PUNCT || t->kind == TK_KEYWORD) && (int)strlen(s) == t->len &&
           strncmp(t->loc, s, (size_t)t->len) == 0;
}

typedef struct {
    token_t *items;
    int count;
    int cap;
} token_list_t;

static token_t *add(token_list_t *list, token_kind_t kind, const char *loc, int len)
{
    if (list->count == list->cap) {
        int cap = list->cap ? list->cap * 2 : 256;
        token_t *items = arena_alloc(sizeof(token_t) * (size_t)cap);
        if (list->count > 0) {
            memcpy(items, list->items, sizeof(token_t) * (size_t)list->count);
        }
        list->items = items;
        list->cap = cap;
    }
    token_t *t = &list->items[list->count++];
    t->kind = kind;
    t->loc = loc;
    t->len = len;
    return t;
}

static bool is_ident_start(char c)
{
    return isalpha((unsigned char)c) || c == '_';
}

static bool is_ident_char(char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

/* Reads one character of a string or character literal at *p, decoding a
 * backslash escape, and advances *p past it. */
static int read_char(const char **p)
{
    const char *start = *p;
    if (**p != '\\') {
        return (unsigned char)*(*p)++;
    }
    (*p)++;
    char c = *(*p)++;
    switch (c) {
        case 'n':
            return '\n';
        case 't':
            return '\t';
        case 'r':
            return '\r';
        case '0':
            return '\0';
        case '\\':
        case '\'':
        case '"':
            return c;
        default:
            error_at(start, "unknown escape sequence '\\%c'", c);
    }
}

static void read_string(token_list_t *list, const char *start)
{
    const char *p = start + 1;
    /* Decoded, a string is never longer than its source. */
    const char *end = p;
    while (*end != '"') {
        if (*end == '\0' || *end == '\n') {
            error_at(start, "unterminated string");
        }
        if (*end == '\\' && end[1] != '\0') {
            end++;
        }
        end++;
    }
    char *buf = arena_alloc((size_t)(end - p) + 1);
    int len = 0;
    while (p < end) {
        buf[len++] = (char)read_char(&p);
    }
    buf[len++] = '\0';
    token_t *t = add(list, TK_STR, start, (int)(end + 1 - start));
    t->str = buf;
    t->str_len = len;
}

static const char *read_char_literal(token_list_t *list, const char *start)
{
    const char *p = start + 1;
    if (*p == '\'' || *p == '\n' || *p == '\0') {
        error_at(start, "empty or unterminated character constant");
    }
    int c = read_char(&p);
    if (*p != '\'') {
        error_at(start, "character constant with more than one character");
    }
    p++;
    token_t *t = add(list, TK_NUM, start, (int)(p - start));
    t->value = (signed char)c; /* char is signed, as on x86-64 Linux */
    return p;
}

static const char *read_number(token_list_t *list, const char *start)
{
    char *end;
    errno = 0;
    /* Base 0: "0x1f" is hexadecimal, "017" octal, anything else decimal. */
    unsigned long long v = strtoull(start, &end, 0);
    if (errno == ERANGE || v > 0x7fffffffffffffffULL) {
        error_at(start, "number too large");
    }
    if (is_ident_char(*end)) {
        error_at(start, "invalid number");
    }
    token_t *t = add(list, TK_NUM, start, (int)(end - start));
    t->value = (long)v;
    return end;
}

token_t *tokenize(const char *source)
{
    token_list_t list = {NULL, 0, 0};
    const char *p = source;
    while (*p) {
        if (isspace((unsigned char)*p)) {
            p++;
            continue;
        }
        if (strncmp(p, "//", 2) == 0) {
            while (*p && *p != '\n') {
                p++;
            }
            continue;
        }
        if (strncmp(p, "/*", 2) == 0) {
            const char *close = strstr(p + 2, "*/");
            if (close == NULL) {
                error_at(p, "unterminated comment");
            }
            p = close + 2;
            continue;
        }
        if (isdigit((unsigned char)*p)) {
            p = read_number(&list, p);
            continue;
        }
        if (*p == '"') {
            read_string(&list, p);
            p += list.items[list.count - 1].len;
            continue;
        }
        if (*p == '\'') {
            p = read_char_literal(&list, p);
            continue;
        }
        if (is_ident_start(*p)) {
            const char *start = p;
            while (is_ident_char(*p)) {
                p++;
            }
            token_t *t = add(&list, TK_IDENT, start, (int)(p - start));
            for (size_t i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i++) {
                if (strlen(KEYWORDS[i]) == (size_t)t->len &&
                    strncmp(start, KEYWORDS[i], (size_t)t->len) == 0) {
                    t->kind = TK_KEYWORD;
                }
            }
            continue;
        }
        bool matched = false;
        for (size_t i = 0; i < sizeof(PUNCTS) / sizeof(PUNCTS[0]); i++) {
            size_t n = strlen(PUNCTS[i]);
            if (strncmp(p, PUNCTS[i], n) == 0) {
                add(&list, TK_PUNCT, p, (int)n);
                p += n;
                matched = true;
                break;
            }
        }
        if (!matched) {
            error_at(p, "unexpected character '%c'", *p);
        }
    }
    add(&list, TK_EOF, p, 0);
    return list.items;
}
