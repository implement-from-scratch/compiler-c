# Source

| File | What it does |
| :--- | :--- |
| `lexer.c` | source text to tokens |
| `parser.c` | tokens to a typed syntax tree: declarations, statements, expressions, scopes |
| `type.c` | the types, their sizes, and their names for messages |
| `codegen.c` | the syntax tree to x86-64 assembly |
| `error.c` | error messages with the source line and a caret |
| `arena.c` | the allocator everything uses |
| `main.c` | the `cmini` command |
