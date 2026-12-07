#ifndef CODEGEN_H
#define CODEGEN_H

#include "parser.h"

#include <stdio.h>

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
void codegen(obj_t *program, FILE *out);

#endif /* CODEGEN_H */
