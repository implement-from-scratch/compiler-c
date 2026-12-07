# Chapter 09: Statements and Control Flow

Statements become jumps between labels. The processor has no `if` or `while`: only a comparison that sets flags, and jumps that are taken or not depending on them.

## if

```c
        case ND_IF: {
            int c = ++g_count;
            gen_expr(n->cond);
            emit("  cmp $0, %%rax");
            emit("  je .L.else.%d", c);
            gen_stmt(n->then);
            emit("  jmp .L.end.%d", c);
            emit(".L.else.%d:", c);
            if (n->els) {
                gen_stmt(n->els);
            }
            emit(".L.end.%d:", c);
            return;
```

The condition's value is compared with zero, because in C any nonzero value is true. `je` ("jump if equal") skips to the `else` part when it was zero. The label numbers come from one counter, so every `if` has its own pair of labels.

## Loops

`while` and `for` are one node kind, and one shape of code:

```c
        case ND_LOOP: {
            /*
             *   init
             * begin:    if (!cond) goto break
             *           body
             * continue: inc
             *           goto begin
             * break:
             */
            int c = n->label;
            if (n->init) {
                gen_stmt(n->init);
            }
            emit(".L.begin.%d:", c);
            if (n->cond) {
                gen_expr(n->cond);
                emit("  cmp $0, %%rax");
                emit("  je .L.break.%d", c);
            }
            gen_stmt(n->body);
            emit(".L.continue.%d:", c);
            if (n->inc) {
                gen_expr(n->inc);
            }
            emit("  jmp .L.begin.%d", c);
            emit(".L.break.%d:", c);
            return;
```

`continue` jumps to the increment, not to the condition, so that `for (i = 0; i < n; i++) { if (...) continue; }` still increments `i`. A loop with no condition, `for (;;)`, simply has no test.

The loop's number was assigned by the parser, which also gave each `break` and `continue` the number of its innermost loop. So the code generator needs no stack of loops of its own:

```c
        case ND_BREAK:
            emit("  jmp .L.break.%d", n->label);
            return;
        case ND_CONTINUE:
            emit("  jmp .L.continue.%d", n->label);
```

## return

Every function has one exit, at the label `.L.return.NAME`. A `return` statement computes its value into `%rax`, where the caller expects it, and jumps there:

```c
        case ND_RETURN:
            if (n->lhs) {
                gen_expr(n->lhs);
            }
            emit("  jmp .L.return.%s", g_fn->name);
            return;
```

Before the label, the code generator puts `mov $0, %rax`, which runs only when execution falls off the end of the function body. C requires `main` to return 0 in that case; for other functions the value does not matter, and the instruction does no harm. After a `return` statement it is dead code, as in the `add` example of chapter 1.

## Blocks

A block generates its statements in order. Declarations have already done their work in the parser: a declaration without an initializer generates nothing at all, and one with an initializer became an assignment statement.
