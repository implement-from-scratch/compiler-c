# Chapter 11: Testing

How do you know a compiler is right? Each output could be checked by hand, but there is a better reference available: every C compiler on the machine. Every test program is valid C, so GCC (or Clang) can compile it too, and both executables must behave the same.

```bash
make test               # unit tests: the lexer and the parser
make integration-test   # every program, compiled by cmini and by cc, compared
make sanitize           # all of it with cmini under ASan and UBSan
make valgrind           # all of it with cmini under valgrind
```

## Differential testing

`tests/integration.py` compiles each file in `tests/programs/` twice, runs both, and compares their output and exit status:

```text
    c = run(WRAPPER + [CMINI, src, "-o", asm])
    if c.returncode != 0:
        check(f"{name}: compiles", False, c.stderr)
        continue
    a = run([CC, asm, "-o", ours])
    if a.returncode != 0:
        check(f"{name}: assembles and links", False, a.stderr)
        continue
    r = run([CC, "-w", "-O0", src, "-o", ref])
    if r.returncode != 0:
        check(f"{name}: the reference compiler accepts it", False, r.stderr)
        continue
    got = run([ours])
    want = run([ref])
    check(f"{name}: same output and exit status ({want.returncode})",
          got.stdout == want.stdout and got.returncode == want.returncode,
          f"cmini: status {got.returncode}\n{got.stdout}\nreference: status {want.returncode}\n{want.stdout}")
```

A test program prints what it computes and returns a number, so both its output and its exit status are checked. From CI:

```text
ok:   arith.c: same output and exit status (42)
ok:   calls.c: same output and exit status (42)
ok:   fib.c: same output and exit status (55)
ok:   gcd.c: same output and exit status (12)
ok:   logic.c: same output and exit status (32)
ok:   loops.c: same output and exit status (15)
ok:   matrix.c: same output and exit status (12)
ok:   pointers.c: same output and exit status (43)
ok:   queens.c: same output and exit status (92)
ok:   scope.c: same output and exit status (2)
ok:   sieve.c: same output and exit status (168)
ok:   sizeof.c: same output and exit status (12)
ok:   sort.c: same output and exit status (0)
ok:   strings.c: same output and exit status (12)
```

Differential testing has one trap: the two compilers may legitimately disagree. C leaves many things unspecified or undefined, such as the order in which a function's arguments are evaluated, or what `a++ + ++a` means. A test that depends on them tests nothing. While writing `loops.c`, a first version printed `c--, --c, c` as three arguments to `printf`; that modifies `c` twice without an intervening sequence point, so it was rewritten with each step in its own statement.

The tests run in CI with both GCC and Clang as the reference, under AddressSanitizer and UndefinedBehaviorSanitizer (which check `cmini` itself, not the programs it compiles), and under valgrind.

## Errors

Each file in `tests/errors/` starts with the error it must produce:

```c example
// expect: 5:12: undeclared variable 'y'
int main()
{
    int x = 1;
    return y + x;
}
```

The test checks the message and the position exactly, and that `cmini` exits with status 1. There are twelve: an undeclared variable, an undeclared function, a missing semicolon, a redefinition, assignment to a constant, dereferencing an `int`, adding two pointers, `break` outside a loop, a wrong number of arguments, returning a value from a `void` function, an unterminated string, and a stray character.

## Unit tests

`tests/test_lexer.c` checks tokens: kinds, values, and positions, longest-match punctuators, decoded strings. `tests/test_parser.c` parses small programs and checks the shape of the tree: that `1 + 2 * 3` has the multiplication below the addition, that `a > b` became `b < a`, that `p + 1` for an `int *` multiplies by 4, that a row of an `int[3][4]` is 16 bytes, that `x += 2` became the address-saving sequence. These would be hard to see in the output of a program, and when a program test fails, they help find which stage is wrong.

## Where to go from here

Each feature `cmini` leaves out touches a known set of places:

- **Bitwise operators** (`& | ^ ~ << >>`): tokens, one precedence level each in the parser, one instruction each in the code generator.
- **`long` and `unsigned`**: new types with their own sizes; unsigned comparisons use different `set` instructions (`setb` instead of `setl`), and unsigned division uses `div`.
- **Structs**: a type with members and offsets, the `.` and `->` operators (an address plus a member offset), and copying a struct by value, which the calling convention makes the hardest part.
- **`switch`, `do`, `goto`**: more statement kinds and labels.
- **A preprocessor**: a stage before the lexer that handles `#include`, `#define`, and conditionals; with it, the programs could include the real `<stdio.h>`, which also needs most of the features above.
- **Better code**: keeping values in registers instead of on the stack, which [chapter 8](./08_generating_expressions.md) outlines.

With enough of these, a compiler like this one can compile itself. That is the usual milestone for a C compiler written in C, and projects such as chibicc and 8cc have reached it with a few thousand lines.
