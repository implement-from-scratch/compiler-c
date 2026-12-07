/* cmini: compiles a small subset of C to x86-64 assembly.
 *
 *   cmini prog.c -o prog.s && cc prog.s -o prog && ./prog
 */
#include "arena.h"
#include "codegen.h"
#include "error.h"
#include "lexer.h"
#include "parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Reads a whole file into the arena, NUL-terminated. */
static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    size_t cap = 4096;
    size_t len = 0;
    char *buf = malloc(cap);
    size_t n;
    while (buf && (n = fread(buf + len, 1, cap - len - 1, f)) > 0) {
        len += n;
        if (cap - len - 1 == 0) {
            char *bigger = realloc(buf, cap * 2);
            if (bigger == NULL) {
                free(buf);
                buf = NULL;
                break;
            }
            buf = bigger;
            cap *= 2;
        }
    }
    fclose(f);
    if (buf == NULL) {
        return NULL;
    }
    char *text = arena_strndup(buf, len);
    free(buf);
    return text;
}

static void usage(const char *prog)
{
    fprintf(stderr, "Usage: %s FILE.c [-o FILE.s]   (assembly goes to stdout without -o)\n", prog);
}

int main(int argc, char *argv[])
{
    const char *input = NULL;
    const char *output = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output = argv[++i];
        } else if (argv[i][0] == '-' || input != NULL) {
            usage(argv[0]);
            return 2;
        } else {
            input = argv[i];
        }
    }
    if (input == NULL) {
        usage(argv[0]);
        return 2;
    }
    char *source = read_file(input);
    if (source == NULL) {
        perror(input);
        return 2;
    }
    error_init(input, source);

    token_t *tokens = tokenize(source);
    obj_t *program = parse(tokens);

    FILE *out = output ? fopen(output, "w") : stdout;
    if (out == NULL) {
        perror(output);
        arena_free_all();
        return 2;
    }
    codegen(program, out);
    int failed = ferror(out);
    if (output) {
        failed |= fclose(out);
    }
    arena_free_all();
    if (failed) {
        fprintf(stderr, "%s: write error\n", output ? output : "stdout");
        return 2;
    }
    return 0;
}
