# Chapter 02: The Lexer

The parser should not have to think about spaces, comments, or how many characters `<=` takes. The lexer (or tokenizer) deals with all that first. It reads the source once, left to right, and produces a list of tokens:

```c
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
```

```c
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
```

A token does not copy its text. `loc` and `len` point into the source, which stays in memory for the whole compilation, so error messages can quote it, and the parser compares names with `strncmp` against the source.

## The main loop

`tokenize` looks at the next character and decides what kind of token starts there:

```c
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
```

The order of the checks matters. A digit starts a number, a letter or underscore starts a name, and only when nothing else fits is the text a punctuator.

## Names and keywords

A name is a letter or underscore followed by letters, digits, and underscores. Keywords look exactly like names, so the lexer reads a name and then checks it against the keyword list:

```c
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
```

Because the whole name is read first, `returns` and `intx` are names, not the keyword followed by a letter.

## Punctuators: longest match

`<=` must be one token, not `<` followed by `=`. The table of punctuators lists the longer ones first, and the lexer takes the first entry that matches:

```c
/* Longest first, so that "<=" is found before "<". */
static const char *const PUNCTS[] = {
    "...", "==", "!=", "<=", ">=", "&&", "||", "++", "--", "+=", "-=", "*=",
    "/=",  "%=", "+",  "-",  "*",  "/",  "%",  "(",  ")",  "{",  "}",  "[",
    "]",   ";",  ",",  "<",  ">",  "=",  "&",  "!",  "?",  ":",
};
```

This is the *maximal munch* rule that C itself specifies: the lexer always takes the longest token it can. It is why `a+++b` means `a++ + b` in C, and why `a- -b` and `a--b` differ.

## Numbers

`strtoull` with base 0 already knows C's notation: `0x1f` is hexadecimal, `017` octal (a leading zero), anything else decimal:

```c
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
```

A number followed directly by a letter (`12abc`) is an error, not a number and a name. A value too large for 63 bits is rejected too: `cmini` keeps every value in a 64-bit signed `long`.

A character constant such as `'a'` is just another way to write a number, so it becomes a `TK_NUM` token with the character's code. `char` is signed on x86-64 Linux, so a character constant whose byte is above 127 (a byte of UTF-8 text, say) has a negative value; the cast to `signed char` gives it that value, as GCC does.

## Strings and escapes

A string literal is decoded once, here, into the bytes the program will see, with a terminating NUL. The parser and the code generator never see backslashes:

```c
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
```

`read_string` first finds the closing quote, which gives an upper bound on the decoded length (an escape is two source characters for one byte), then decodes into a buffer of that size. A newline or the end of the file before the closing quote is an error that points at the opening quote, the most useful place to look.

## Comments

Comments are skipped like whitespace. `/* ... */` searches for the closing `*/` with `strstr`; C comments do not nest, so the first `*/` ends it, and a comment that is never closed is an error at its start.

## What the preprocessor would have done

A real C compiler runs the preprocessor before the lexer: it removes comments, includes headers, and expands macros. `cmini` has no preprocessor, so programs cannot `#include <stdio.h>`. Instead each program declares what it uses from the C library, which is what the header would have done:

```c example
int printf(char *fmt, ...);
int puts(char *s);
```
