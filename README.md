# C Compiler in C

`cmini`, a compiler for a subset of C built from scratch. It reads C source, checks it, and writes x86-64 assembly that the GNU assembler and linker turn into an executable. Programs compiled with it call the C library (`printf`, `puts`) like any other. It is an educational implementation, not meant for production use.

```text
$ ./cmini tests/programs/queens.c -o queens.s && cc queens.s -o queens && ./queens
92 solutions
```

## Architecture Overview

```text
             +-----------+          +------------+           +------------+
source  -->  | lexer.c   |  tokens  | parser.c   |  typed    | codegen.c  |  --> assembly
text         | tokens    |  ----->  | AST,       |  AST ---> | stack      |
             | with      |          | scopes,    |           | machine on |
             | positions |          | types      |           | x86-64     |
             +-----------+          +------------+           +------------+
                     \                    |                        /
                      +---- error.c: file:line:col messages ------+
                      +---- arena.c: every allocation, freed once +
```

- **`src/lexer.c`**: splits the source into tokens (names, keywords, numbers, character constants, strings with escapes, punctuators by longest match), each pointing back into the source.
- **`src/parser.c`**: a recursive-descent parser for declarations, statements, and expressions with C's precedence; resolves names through nested scopes; types every expression; rewrites `a[i]`, pointer arithmetic, `+=`, `++`, and `sizeof` into simpler operations.
- **`src/type.c`**: `int`, `char`, `void`, pointers, arrays, and function types, with their sizes and alignments.
- **`src/codegen.c`**: x86-64 assembly in AT&T syntax: every expression into `%rax`, operands saved on the stack, locals at offsets from `%rbp`, calls by the System V AMD64 ABI.
- **`src/error.c`**, **`src/arena.c`**, **`src/main.c`**: error messages with a caret under the problem, the allocator, and the command line.

## Memory Layout

Inside the compiler, everything is allocated from an arena of 64 KiB blocks and freed at exit. Tokens are one array; the AST is a tree of `node_t` linked by pointers; every variable is an `obj_t`:

```text
token_t[]:  | KEYWORD int | IDENT main | PUNCT ( | ... | EOF |     each: kind, loc -> source, len,
                                                                  value or decoded string

node_t (x = a[i] + 1):            obj_t "a" (global)        obj_t "x" (local)
  ASSIGN, type int                  type -> int[10]           type -> int
    lhs -> VAR x  ---------------------------------------->   offset -4
    rhs -> ADD                     ^
             lhs -> DEREF          |
                      lhs -> ADD   |
                               lhs -> VAR a
                               rhs -> MUL (i, 4)
             rhs -> NUM 1
```

In the compiled program, each call has a stack frame addressed from `%rbp`:

```text
higher addresses
+--------------------+
| argument 7, 8, ... |  16(%rbp), 24(%rbp), ...   only for calls with more than 6
| return address     |  8(%rbp)                   pushed by call
| caller's %rbp      |  0(%rbp)   <- %rbp         pushed by the prologue
| local, local, ...  |  -4(%rbp), -16(%rbp), ...  each aligned to its size
| (padding)          |            <- %rsp         frame size a multiple of 16
| pushed operands    |  while an expression is computed
+--------------------+
lower addresses
```

Globals live in `.data` (initialized, or zero-filled), string literals in `.rodata`, code in `.text`.

## How it Works

1. **Read** the file, and **tokenize** it into an array ending with an EOF token.
2. **Parse** the tokens into functions and globals. Names are resolved and every expression gets a type as it is built; errors stop compilation with `file:line:col` and a caret.
3. **Lay out** each function's frame: every local gets an offset from `%rbp`.
4. **Generate**: data for globals and strings; for each function a prologue, the statements (expressions computed into `%rax` with the stack as scratch space, control flow as labels and jumps), and an epilogue.
5. **Assemble and link** with the system's `cc`, which also links the C library.

## Building and Testing

Linux on x86-64. Requires a C11 compiler, `make`, the GNU assembler and linker (`build-essential` on Debian and Ubuntu), and Python 3 for the integration tests.

```bash
make build                     # ./cmini
./cmini prog.c -o prog.s       # or without -o: assembly on standard output
cc prog.s -o prog && ./prog
make test                      # unit tests (lexer, parser)
make integration-test          # every tests/programs/*.c compiled by cmini and by cc, compared
make check                     # format-check, cppcheck, docs-check, unit and integration tests
make sanitize                  # everything under ASan and UBSan
make valgrind                  # everything under valgrind
make docker-check              # check and sanitize inside the Dockerfile's image
```

Formatting uses clang-format 18.1.8 (`pipx install clang-format==18.1.8`), the version CI pins.

## Documentation

The guide in [docs/](docs/README.md) explains the code chapter by chapter:

1. [What a Compiler Does](docs/01_what_a_compiler_does.md)
2. [The Lexer](docs/02_the_lexer.md)
3. [Grammar and Parsing](docs/03_grammar_and_parsing.md)
4. [Types](docs/04_types.md)
5. [Names and Scopes](docs/05_names_and_scopes.md)
6. [Pointers and Arrays](docs/06_pointers_and_arrays.md)
7. [x86-64 in Brief](docs/07_x86_64_in_brief.md)
8. [Generating Expressions](docs/08_generating_expressions.md)
9. [Statements and Control Flow](docs/09_statements_and_control_flow.md)
10. [Functions and Calls](docs/10_functions_and_calls.md)
11. [Testing](docs/11_testing.md)

## Limitations

A subset of C: `int`, `char`, `void`, pointers, and arrays only (no structs, `long`, `unsigned`, or floating point), no bitwise operators, casts, `switch`, `do`, `goto`, or initializer lists, no preprocessor, and at most six parameters per function. Stops at the first error. No optimization: every value goes through the stack.

## License

MIT. See [LICENSE](LICENSE).
