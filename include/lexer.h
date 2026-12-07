#ifndef LEXER_H
#define LEXER_H

#include <stdbool.h>

/*
 * The lexer turns source text into tokens:
 *
 *   int main() { return 4 + x; }
 *
 *   KEYWORD int | IDENT main | PUNCT ( | PUNCT ) | PUNCT { | KEYWORD return
 *   | NUM 4 | PUNCT + | IDENT x | PUNCT ; | PUNCT } | EOF
 *
 * Every token points back into the source (loc, len), so error messages
 * can show where it came from.
 */

typedef enum {
    TK_IDENT,   /* a name */
    TK_KEYWORD, /* int, return, ... */
    TK_PUNCT,   /* operators and punctuation */
    TK_NUM,     /* an integer or character constant */
    TK_STR,     /* a string literal */
    TK_EOF,
} token_kind_t;

typedef struct {
    token_kind_t kind;
    const char *loc; /* where it starts in the source */
    int len;         /* how many source characters it covers */
    long value;      /* TK_NUM */
    char *str;       /* TK_STR: the bytes, escapes decoded, NUL added */
    int str_len;     /* TK_STR: bytes in str, the NUL included */
} token_t;

/* Tokenizes source. Returns an array that ends with a TK_EOF token. Exits
 * with an error message on invalid input. */
token_t *tokenize(const char *source);

/* Whether a token is the punctuator or keyword s. */
bool token_is(const token_t *t, const char *s);

#endif /* LEXER_H */
