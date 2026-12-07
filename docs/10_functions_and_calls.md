# Chapter 10: Functions and Calls

## The stack frame

Each call to a function gets its own *stack frame* for its local variables, so that recursive calls do not overwrite each other's. `%rbp` points at a fixed place in the frame for the whole call, and every local is at a constant offset from it:

```c
/* Gives every local a place in the stack frame, below %rbp:
 *
 *   higher addresses
 *   | return address |
 *   | saved %rbp     |  <- %rbp
 *   | local          |  -4(%rbp)   an int
 *   | local          |  -16(%rbp)  a pointer, aligned to 8
 *   | ...            |
 *   |                |  <- %rsp = %rbp - stack_size, a multiple of 16
 */
static void assign_offsets(obj_t *fn)
{
    int offset = 0;
    for (obj_t *var = fn->locals; var; var = var->next) {
        offset = align_to(offset + var->type->size, var->type->align);
        var->offset = -offset;
    }
    fn->stack_size = align_to(offset, 16);
}
```

Every local of the function gets its own slot, including variables in inner blocks and the hidden temporaries of compound assignments. A real compiler would let variables whose blocks never overlap share a slot.

## Prologue and epilogue

```c
    /* Prologue: save the caller's frame pointer, make room for locals. */
    emit("  push %%rbp");
    emit("  mov %%rsp, %%rbp");
    emit("  sub $%d, %%rsp", fn->stack_size);
    for (int i = 0; i < fn->type->nparams; i++) {
        store_param(i, fn->params[i]);
    }
    gen_stmt(fn->body);
    if (g_depth != 0) {
        error_at(fn->loc, "internal error: stack depth %d after '%s'", g_depth, fn->name);
    }
    /* Falling off the end returns 0, which C requires of main. */
    emit("  mov $0, %%rax");
    emit(".L.return.%s:", fn->name);
    emit("  mov %%rbp, %%rsp");
    emit("  pop %%rbp");
    emit("  ret");
```

The prologue saves the caller's `%rbp`, makes `%rbp` point at the saved copy, and moves `%rsp` down past the locals. The epilogue undoes it: `%rsp` back to `%rbp`, the caller's `%rbp` restored, return.

Parameters arrive in registers, and the prologue stores each into its local slot, using the register name of the right size (`%edi` for an `int`, `%dil` for a `char`):

```c
static void store_param(int reg, const obj_t *var)
{
    switch (var->type->size) {
        case 1:
            emit("  mov %s, %d(%%rbp)", ARG8[reg], var->offset);
            return;
        case 4:
            emit("  mov %s, %d(%%rbp)", ARG32[reg], var->offset);
            return;
        default:
            emit("  mov %s, %d(%%rbp)", ARG64[reg], var->offset);
            return;
    }
}
```

From then on, a parameter is an ordinary local variable.

## Calls

A call evaluates its arguments, puts them where the calling convention says, keeps the stack aligned, and calls:

```c
static void gen_call(node_t *n)
{
    node_t *args[MAX_ARGS];
    int nargs = 0;
    for (node_t *arg = n->args; arg; arg = arg->next) {
        args[nargs++] = arg;
    }
    /*
     * Arguments 7 and up go on the stack, the 7th at the lowest address,
     * and %rsp must be a multiple of 16 at the call. It is at the start of
     * every function body, so count what is on the stack now plus the
     * stack arguments, and pad with 8 bytes if that is odd.
     */
    int stack_args = nargs > 6 ? nargs - 6 : 0;
    int pad = (g_depth + stack_args) % 2;
    if (pad) {
        emit("  sub $8, %%rsp");
        g_depth++;
    }
    /* Evaluate the arguments onto the stack from last to first, then pop
     * the first six into their registers (an argument may itself contain
     * a call, which would overwrite registers filled earlier). The rest
     * are left on the stack in the right order. */
    for (int i = nargs - 1; i >= 0; i--) {
        gen_expr(args[i]);
        push();
    }
    for (int i = 0; i < nargs && i < 6; i++) {
        pop(ARG64[i]);
    }
    emit("  mov $0, %%eax"); /* variadic callees read %al: no vector registers used */
    emit("  call %s", n->func->name);
    if (stack_args + pad > 0) {
        emit("  add $%d, %%rsp", 8 * (stack_args + pad));
        g_depth -= stack_args + pad;
    }
    /* A callee returning int or char sets only part of %rax. */
    if (n->type->kind == TY_INT) {
        emit("  movslq %%eax, %%rax");
    } else if (n->type->kind == TY_CHAR) {
        emit("  movsbq %%al, %%rax");
    }
}
```

Three details deserve a closer look.

**The arguments are pushed, not computed into registers directly.** An argument can contain a call, as in `add(add(1, 2), add(3, 4))`, and that inner call would overwrite `%rdi` and `%rsi` if they had been filled already. Computing every argument onto the stack first and popping them into registers only at the end avoids that. The arguments are evaluated last to first, as GCC usually does on x86-64, which leaves the seventh and later arguments on the stack in the order the callee expects.

**Alignment.** `%rsp` is a multiple of 16 inside every function body, after the prologue (the call pushed 8 bytes, `push %rbp` 8 more, and the frame size is a multiple of 16). Each value on the stack moves it by 8, so `g_depth` says whether it is aligned. If the values on the stack plus the stack arguments are an odd number, 8 bytes of padding go below the arguments, and both are removed after the call.

**Return values.** A callee returning `int` sets only `%eax`. C library functions leave garbage in the upper half of `%rax`, so after the call the result is sign-extended to 64 bits, as every value in `cmini` is.

The `calls.c` test passes ten arguments to `printf`, with a nested call among them, and checks the output against the system compiler's.

## Global data

Globals and string literals become labeled data:

```c
static void gen_data(const obj_t *var)
{
    const type_t *t = var->type;
    fputc('\n', g_out); /* a blank line between sections */
    if (var->is_string) {
        emit("  .section .rodata");
    } else {
        emit("  .data");
        emit("  .globl %s", var->name);
    }
    emit("  .align %d", t->align);
    emit("%s:", var->name);
    if (var->init_data) {
        for (int i = 0; i < t->size; i++) {
            emit("  .byte %d", (unsigned char)var->init_data[i]);
        }
    } else if (var->init_label) {
        emit("  .quad %s", var->init_label);
    } else if (var->has_init_value && t->size == 1) {
        emit("  .byte %ld", var->init_value);
    } else if (var->has_init_value) {
        emit("  .long %ld", var->init_value);
    } else {
        emit("  .zero %d", t->size);
    }
}
```

A global without an initializer is filled with zeros, as C requires; string literals go into `.rodata`, where writing to them crashes the program, as it does with GCC.

The file ends with an empty section named `.note.GNU-stack`. Its presence tells the linker that the code does not need an executable stack; without it, the GNU linker assumes the opposite, warns, and marks the stack executable, which makes some attacks easier.
