# Chapter 08: Generating Expressions

`cmini` generates code as if the machine were a *stack machine*: every expression leaves its value in `%rax`, and an operation that needs two values keeps one of them on the stack while it computes the other. It is far from the best code, but it is correct for any expression, however deeply nested, with almost no bookkeeping.

```c
/*
 * Writes x86-64 assembly (AT&T syntax, for the GNU assembler) for a parsed
 * program. The code is that of a stack machine: every expression leaves
 * its value in %rax, and a binary operator saves its right operand on the
 * stack while it computes the left one:
 *
 *   a - b        ...b...         value of b in %rax
 *                push %rax
 *                ...a...         value of a in %rax
 *                pop %rdi        b
 *                sub %rdi, %rax  a - b
 */
```

## Binary operators

All binary operators share one pattern: compute the right operand, push it, compute the left operand, pop the right one into `%rdi`, and combine:

```c
    /* Binary operators: right operand first, saved on the stack. */
    gen_expr(n->rhs);
    push();
    gen_expr(n->lhs);
    pop("%rdi");
    switch (n->kind) {
        case ND_ADD:
            emit("  add %%rdi, %%rax");
            return;
        case ND_SUB:
            emit("  sub %%rdi, %%rax");
            return;
        case ND_MUL:
            emit("  imul %%rdi, %%rax");
```

Because the operands are computed by the same function, recursively, `(a + b) * (c - d)` works with no special care: the inner pushes and pops pair up like parentheses. `g_depth` counts the values on the stack at each moment; it matters for function calls, and it must be back to zero at the end of every function, which `gen_function` checks.

Division uses `idiv`, which divides the 128-bit value in `%rdx:%rax` by its operand. `cqo` first fills `%rdx` with copies of the sign bit of `%rax`, making a 128-bit signed number:

```c
        case ND_DIV:
        case ND_MOD:
            /* idiv divides %rdx:%rax by its operand; cqo fills %rdx with
             * the sign of %rax. The quotient is left in %rax, the
             * remainder in %rdx. */
            emit("  cqo");
            emit("  idiv %%rdi");
            if (n->kind == ND_MOD) {
                emit("  mov %%rdx, %%rax");
            }
            return;
```

`idiv` rounds toward zero, as C requires, so `-7 / 2` is `-3` and `-7 % 2` is `-1`.

Comparisons set the flags with `cmp` and turn one flag into 0 or 1 with a `set` instruction, which writes one byte; `movzbq` extends it to the whole register:

```c
            emit("  cmp %%rdi, %%rax");
            emit("  %s %%al", set);
            emit("  movzbq %%al, %%rax");
```

## Variables: addresses first

A variable is a place in memory. To read it, the code generator first computes its address, then loads from it:

```c
static void gen_addr(node_t *n)
{
    switch (n->kind) {
        case ND_VAR:
            if (n->var->is_local) {
                emit("  lea %d(%%rbp), %%rax", n->var->offset);
            } else {
                emit("  lea %s(%%rip), %%rax", n->var->name);
            }
            return;
        case ND_DEREF:
            gen_expr(n->lhs); /* the pointer's value is the address */
            return;
        case ND_COMMA:
            gen_expr(n->lhs);
            gen_addr(n->rhs);
            return;
        default:
            error_at(n->loc, "not an lvalue");
    }
}
```

A local is at a fixed offset from `%rbp`; a global is at a label, addressed relative to the instruction pointer (`name(%rip)`), so that the code works wherever the executable is loaded, as Linux's default position-independent executables require. A dereference `*p` needs no instruction of its own: the address is simply the value of `p`.

Assignment computes the target's address, saves it, computes the value, and stores:

```c
        case ND_ASSIGN:
            gen_addr(n->lhs);
            push();
            gen_expr(n->rhs);
            store(n->type);
            return;
```

```c
/* Stores %rax at the address on top of the stack. */
static void store(const type_t *t)
{
    pop("%rdi");
    switch (t->kind) {
        case TY_CHAR:
            emit("  mov %%al, (%%rdi)");
            return;
        case TY_INT:
            emit("  mov %%eax, (%%rdi)");
            return;
        default:
            emit("  mov %%rax, (%%rdi)");
            return;
    }
}
```

The size of the store comes from the type: writing all 8 bytes of `%rax` into a 4-byte `int` would overwrite the 4 bytes after it.

## Short-circuit operators

`a && b` must not evaluate `b` if `a` is false: C programs rely on it in tests such as `p != 0 && *p == 'x'`. So `&&` and `||` are not binary operators for the code generator but small pieces of control flow:

```c
        case ND_LOGAND:
        case ND_LOGOR: {
            /* Short-circuit: the right side runs only if the left side
             * did not already decide the result. */
            int c = ++g_count;
            const char *jump = n->kind == ND_LOGAND ? "je" : "jne";
            int decided = n->kind == ND_LOGAND ? 0 : 1;
            gen_expr(n->lhs);
            emit("  cmp $0, %%rax");
            emit("  %s .L.decided.%d", jump, c);
            gen_expr(n->rhs);
            emit("  cmp $0, %%rax");
            emit("  %s .L.decided.%d", jump, c);
            emit("  mov $%d, %%rax", 1 - decided);
            emit("  jmp .L.end.%d", c);
            emit(".L.decided.%d:", c);
            emit("  mov $%d, %%rax", decided);
            emit(".L.end.%d:", c);
            return;
```

Every use of `&&` gets its own label number from `g_count`, so the labels of nested and repeated operators never collide. The conditional operator `c ? a : b` is the same idea with two branches, each computing its value into `%rax`. The `logic.c` test counts calls to functions with side effects to check that the right operands run exactly when they should.

## What a better compiler would do

The stack-machine code moves every value through memory. In `add`, from [chapter 1](./01_what_a_compiler_does.md), the parameters are stored to the stack, loaded back, pushed, popped, and added: ten instructions between the prologue and the epilogue, where `gcc -O2` needs one. A real compiler keeps values in registers (*register allocation*), works out which variables can live in registers for their whole lifetime, folds constant expressions, and removes code that has no effect. Each of those is a separate pass over an intermediate representation between the AST and the assembly. They are the bulk of the work in GCC and LLVM, and `cmini` has none so that the translation itself stays easy to see.
