# compiler-c Documentation

This guide builds `cmini`, a compiler for a subset of C that produces x86-64 assembly: a lexer, a recursive-descent parser that builds a typed syntax tree, and a code generator that follows the System V calling convention, so its programs can call the C library. Read the chapters in order; each one explains one part of the code and names the file it lives in.

## Part 1: The Front End

1. [What a Compiler Does](./01_what_a_compiler_does.md): the pipeline, the language, error messages, and the arena (`src/main.c`, `src/error.c`, `src/arena.c`).
2. [The Lexer](./02_the_lexer.md): tokens, longest match, numbers, strings, and comments (`src/lexer.c`).
3. [Grammar and Parsing](./03_grammar_and_parsing.md): precedence as a grammar, recursive descent, statements (`src/parser.c`).
4. [Types](./04_types.md): declarators, sizes, typing the tree, and type errors (`src/type.c`, `src/parser.c`).
5. [Names and Scopes](./05_names_and_scopes.md): variables, nested scopes, string literals, globals, prototypes (`src/parser.c`).
6. [Pointers and Arrays](./06_pointers_and_arrays.md): scaling, decay, subscripts, assignment operators, `sizeof` (`src/parser.c`).

## Part 2: The Back End

7. [x86-64 in Brief](./07_x86_64_in_brief.md): registers, AT&T syntax, the stack, and the calling convention.
8. [Generating Expressions](./08_generating_expressions.md): a stack machine in registers, addresses, loads and stores, short circuits (`src/codegen.c`).
9. [Statements and Control Flow](./09_statements_and_control_flow.md): labels and jumps for `if`, loops, `break`, `continue`, `return` (`src/codegen.c`).
10. [Functions and Calls](./10_functions_and_calls.md): stack frames, parameters, calls, alignment, and data (`src/codegen.c`).

## Part 3: Proving It Works

11. [Testing](./11_testing.md): differential testing against GCC and Clang, error tests, and what to add next (`tests/`).
