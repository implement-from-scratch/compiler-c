# Chapter 01: What a Compiler Does

A compiler translates a program from one language into another. This guide builds `cmini`, which translates a small subset of C into x86-64 assembly, the human-readable form of the machine code an x86-64 processor runs. The GNU assembler turns that into machine code, and the linker joins it with the C library into an executable:

```text
prog.c --cmini--> prog.s --as--> prog.o --ld + libc--> prog
```

`cc` runs the last two steps for us:

```bash
./cmini prog.c -o prog.s
cc prog.s -o prog
./prog
```

## The pipeline

`cmini` works in three stages, each in its own file:

| Stage | File | Input | Output |
|-------|------|-------|--------|
| Lexing | `src/lexer.c` | the source text | tokens: `int`, `main`, `(`, `)`, `{`, ... |
| Parsing | `src/parser.c` | tokens | an abstract syntax tree (AST) with a type on every expression |
| Code generation | `src/codegen.c` | the AST | assembly |

`src/main.c` runs them in order:

```c
    token_t *tokens = tokenize(source);
    obj_t *program = parse(tokens);
```

The first two stages are the *front end*: they understand C and reject what is not valid C. The last is the *back end*: it knows the machine. In a production compiler there are many stages in between, which analyze and optimize the program in an intermediate representation; `cmini` has none, so the code it produces is simple and slow, and easy to follow.

Here is a whole function as `cmini` compiles it, from a CI run:

```c example
int add(int a, int b)
{
    return a + b;
}
```

```text
  .globl add
  .text
add:
  push %rbp
  mov %rsp, %rbp
  sub $16, %rsp
  mov %edi, -8(%rbp)
  mov %esi, -4(%rbp)
  lea -4(%rbp), %rax
  movslq (%rax), %rax
  push %rax
  lea -8(%rbp), %rax
  movslq (%rax), %rax
  pop %rdi
  add %rdi, %rax
  jmp .L.return.add
  mov $0, %rax
.L.return.add:
  mov %rbp, %rsp
  pop %rbp
  ret
```

`gcc -O2` compiles the same function to two instructions, `lea (%rdi,%rsi), %eax` and `ret`. Every line of the longer version has a reason, and by the end of Part 2 each will be clear.

## The language

`cmini` accepts a subset of C that is enough to write real programs (the test suite has quicksort, the eight queens, a sieve of Eratosthenes, matrix multiplication):

- types `int` (4 bytes), `char` (1 byte, signed), `void`, pointers, and arrays of any of them, including arrays of arrays;
- global and local variables, block scopes, globals initialized with a constant or a string;
- functions with up to six parameters, prototypes (also variadic ones, such as `printf`), recursion, and calls to C library functions with up to 32 arguments;
- `if`, `else`, `while`, `for`, `break`, `continue`, `return`;
- operators: `+ - * / %`, comparisons, `&& || !`, `?:`, `,`, `=` and `+= -= *= /= %=`, `++` and `--`, unary `& * + -`, `[]`, `sizeof`;
- decimal, octal, and hexadecimal integers, character constants, and string literals with the common escapes.

Not supported: structs, unions, and enums; `long`, `unsigned`, `short`, and floating point; bitwise operators; casts; `switch`, `do`, and `goto`; function pointers; initializer lists; and the preprocessor (so no `#include`: a program declares the library functions it calls, as in `int printf(char *fmt, ...);`). [Testing](./11_testing.md) ends with what adding each would take.

Every test program is also valid C. The tests compile each one with `cmini` and with the system's C compiler and check that both executables print the same output and exit with the same status.

## Errors

A compiler spends much of its code on programs that are wrong. `cmini` stops at the first error and points at it:

```text
tests/errors/undeclared.c:5:12: error: undeclared variable 'y'
        return y + x;
               ^
```

Every token remembers where it starts in the source, and so does every AST node. `error_at` in `src/error.c` turns such a position into a line, a column, and the caret:

```c
void error_at(const char *loc, const char *fmt, ...)
{
    /* Find the line containing loc, and its number, by scanning from the
     * start: errors are rare, so there is no need to track lines as we go. */
    const char *line = g_source;
    int line_no = 1;
    for (const char *p = g_source; p < loc; p++) {
        if (*p == '\n') {
            line = p + 1;
            line_no++;
        }
    }
    const char *end = loc;
    while (*end && *end != '\n') {
        end++;
    }
    int col = (int)(loc - line) + 1;

    fprintf(stderr, "%s:%d:%d: error: ", g_filename, line_no, col);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    /* The line, then a caret under the column. Tabs are copied so that the
     * caret lines up however wide the terminal shows them. */
    fprintf(stderr, "\n    %.*s\n    ", (int)(end - line), line);
    for (int i = 0; i < col - 1; i++) {
        fputc(line[i] == '\t' ? '\t' : ' ', stderr);
    }
    fprintf(stderr, "^\n");
    arena_free_all();
    exit(1);
}
```


The scan from the start of the file to find the line number is slow, but it runs once, for the error that ends the compilation. Tracking line numbers in every token would cost something for every program that compiles.

## Memory

A compiler creates many small objects (tokens, nodes, types, symbols) that all live until it exits. `cmini` allocates them from an arena: large blocks that are carved up in order and freed all at once at the end.

```c
/*
 * One arena for the whole compilation. A compiler builds many small
 * objects (tokens, AST nodes, types, symbols) that all live until it
 * exits, so instead of freeing each one, it allocates them from large
 * blocks and frees the blocks together at the end:
 *
 *   g_blocks -> [ next | used | bytes ......... ] -> [ next | ... ] -> NULL
 *                                  ^ bump pointer
 */
```

Nothing is ever freed one object at a time, so nothing can be freed twice or used after it is freed.
