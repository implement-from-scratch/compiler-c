#include "codegen.h"

#include "error.h"

#include <stdarg.h>
#include <stdlib.h>

static FILE *g_out;
static int g_depth; /* values pushed on the stack right now */
static int g_count; /* labels made so far */
static obj_t *g_fn; /* the function being generated */

/* The System V AMD64 calling convention passes the first six integer
 * arguments in these registers, and returns the result in %rax. */
static const char *const ARG64[] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};
static const char *const ARG32[] = {"%edi", "%esi", "%edx", "%ecx", "%r8d", "%r9d"};
static const char *const ARG8[] = {"%dil", "%sil", "%dl", "%cl", "%r8b", "%r9b"};

__attribute__((format(printf, 1, 2))) static void emit(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_out, fmt, ap);
    va_end(ap);
    fputc('\n', g_out);
}

static void push(void)
{
    emit("  push %%rax");
    g_depth++;
}

static void pop(const char *reg)
{
    emit("  pop %s", reg);
    g_depth--;
}

static int align_to(int n, int align)
{
    return (n + align - 1) / align * align;
}

static void gen_expr(node_t *n);
static void gen_stmt(node_t *n);

/* Puts the address of an lvalue in %rax. */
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

/* Replaces the address in %rax with the value stored there. An array is
 * not loaded: used as a value, it means the address of its first element. */
static void load(const type_t *t)
{
    switch (t->kind) {
        case TY_ARRAY:
            return;
        case TY_CHAR:
            emit("  movsbq (%%rax), %%rax"); /* sign-extend 1 byte to 8 */
            return;
        case TY_INT:
            emit("  movslq (%%rax), %%rax"); /* sign-extend 4 bytes to 8 */
            return;
        default:
            emit("  mov (%%rax), %%rax");
            return;
    }
}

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

static void gen_expr(node_t *n)
{
    switch (n->kind) {
        case ND_NUM:
            emit("  mov $%ld, %%rax", n->val);
            return;
        case ND_VAR:
            gen_addr(n);
            load(n->type);
            return;
        case ND_DEREF:
            gen_expr(n->lhs);
            load(n->type);
            return;
        case ND_ADDR:
            gen_addr(n->lhs);
            return;
        case ND_ASSIGN:
            gen_addr(n->lhs);
            push();
            gen_expr(n->rhs);
            store(n->type);
            return;
        case ND_NEG:
            gen_expr(n->lhs);
            emit("  neg %%rax");
            return;
        case ND_NOT:
            gen_expr(n->lhs);
            emit("  cmp $0, %%rax");
            emit("  sete %%al");
            emit("  movzbq %%al, %%rax");
            return;
        case ND_COMMA:
            gen_expr(n->lhs);
            gen_expr(n->rhs);
            return;
        case ND_CALL:
            gen_call(n);
            return;
        case ND_COND: {
            int c = ++g_count;
            gen_expr(n->cond);
            emit("  cmp $0, %%rax");
            emit("  je .L.else.%d", c);
            gen_expr(n->then);
            emit("  jmp .L.end.%d", c);
            emit(".L.else.%d:", c);
            gen_expr(n->els);
            emit(".L.end.%d:", c);
            return;
        }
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
        }
        default:
            break;
    }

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
            return;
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
        case ND_EQ:
        case ND_NE:
        case ND_LT:
        case ND_LE: {
            const char *set = n->kind == ND_EQ   ? "sete"
                              : n->kind == ND_NE ? "setne"
                              : n->kind == ND_LT ? "setl"
                                                 : "setle";
            emit("  cmp %%rdi, %%rax");
            emit("  %s %%al", set);
            emit("  movzbq %%al, %%rax");
            return;
        }
        default:
            error_at(n->loc, "cannot generate code for this expression");
    }
}

static void gen_stmt(node_t *n)
{
    switch (n->kind) {
        case ND_EXPR_STMT:
            gen_expr(n->lhs);
            return;
        case ND_RETURN:
            if (n->lhs) {
                gen_expr(n->lhs);
            }
            emit("  jmp .L.return.%s", g_fn->name);
            return;
        case ND_BLOCK:
            for (node_t *s = n->body; s; s = s->next) {
                gen_stmt(s);
            }
            return;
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
        }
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
        }
        case ND_BREAK:
            emit("  jmp .L.break.%d", n->label);
            return;
        case ND_CONTINUE:
            emit("  jmp .L.continue.%d", n->label);
            return;
        default:
            error_at(n->loc, "cannot generate code for this statement");
    }
}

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

static void gen_function(obj_t *fn)
{
    g_fn = fn;
    assign_offsets(fn);
    fputc('\n', g_out); /* a blank line between sections */
    emit("  .globl %s", fn->name);
    emit("  .text");
    emit("%s:", fn->name);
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
}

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

void codegen(obj_t *program, FILE *out)
{
    g_out = out;
    g_depth = 0;
    for (obj_t *obj = program; obj; obj = obj->next) {
        if (!obj->is_function) {
            gen_data(obj);
        }
    }
    for (obj_t *obj = program; obj; obj = obj->next) {
        if (obj->is_function && obj->is_definition) {
            gen_function(obj);
        }
    }
    /* Tell the linker this code does not need an executable stack. */
    fputc('\n', g_out); /* a blank line between sections */
    emit("  .section .note.GNU-stack,\"\",@progbits");
}
