# Tests

- `test_lexer.c`, `test_parser.c`: unit tests for tokens and for the shape and types of the syntax tree.
- `programs/*.c`: programs in the language `cmini` accepts, which is a subset of C. `integration.py` compiles each with `cmini` and with the system compiler (`$CC`, default `cc`) and checks that both executables print the same thing and exit with the same status.
- `errors/*.c`: invalid programs. The first line of each names the error it must produce: `// expect: LINE:COL: message`.

```bash
make test                 # unit tests
make test-one T=parser    # only tests/test_parser.c
make integration-test     # programs and errors
```

A new test program must be valid C whose behavior the C standard fully defines: no evaluation-order dependencies, no signed overflow, and nothing read before it is written. Otherwise the two compilers may disagree without either being wrong.
