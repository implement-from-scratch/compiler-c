# Chapter 07: x86-64 in Brief

The code generator writes assembly for x86-64 processors, in the AT&T syntax that the GNU assembler uses by default. This chapter covers the part of the machine and the conventions that `cmini` relies on, and nothing more.

## Registers

An x86-64 processor has sixteen 64-bit general-purpose registers. `cmini` uses only a few:

| Register | Used for |
|----------|----------|
| `%rax` | the value of the current expression; a function's return value |
| `%rdi` | the second operand of a binary operation; the first argument of a call |
| `%rsi %rdx %rcx %r8 %r9` | arguments 2 to 6 of a call; `%rdx` also holds the remainder of a division |
| `%rsp` | the stack pointer |
| `%rbp` | the frame pointer: a fixed point in the current function's stack frame |

Each register also has names for its lower parts: `%eax` is the low 32 bits of `%rax`, `%al` the low 8. Writing `%eax` sets the upper 32 bits of `%rax` to zero; writing `%al` leaves the rest of `%rax` alone.

## AT&T syntax

In AT&T syntax the source comes first and the destination last, registers start with `%`, and constants with `$`:

```text
mov $5, %rax          rax = 5
add %rdi, %rax        rax = rax + rdi
mov %rax, (%rdi)      the 8 bytes at address rdi = rax
mov -8(%rbp), %rax    rax = the 8 bytes at address rbp - 8
lea -8(%rbp), %rax    rax = rbp - 8   (the address itself: "load effective address")
movslq (%rax), %rax   rax = the 4 bytes at address rax, sign-extended to 8
movsbq (%rax), %rax   rax = the byte at address rax, sign-extended to 8
```

Intel syntax, used in Intel's manuals, writes the destination first (`mov rax, 5`). Both describe the same instructions.

## The stack

The stack grows down: `push %rax` subtracts 8 from `%rsp` and stores `%rax` at the new `%rsp`; `pop %rdi` loads from `%rsp` into `%rdi` and adds 8. `call f` pushes the address of the next instruction and jumps to `f`; `ret` pops that address and jumps back.

## The calling convention

Code compiled by `cmini` calls `printf`, and could be called from code compiled by GCC, so it must follow the same rules for calls: the *System V AMD64 ABI*, which Linux uses. The parts that matter here:

- The first six integer or pointer arguments go in `%rdi`, `%rsi`, `%rdx`, `%rcx`, `%r8`, `%r9`, in that order. Further arguments go on the stack, the seventh at the lowest address.
- The return value comes back in `%rax`. A function returning `int` sets only `%eax`; the upper half of `%rax` is not specified.
- `%rsp` must be a multiple of 16 at the moment of the `call` instruction. Functions may rely on it, and some do: SSE instructions that save registers to aligned stack slots crash on a misaligned stack, and `printf` uses them.
- For a variadic function such as `printf`, `%al` holds the number of vector registers used for floating-point arguments; `cmini` never passes any, so it sets `%eax` to 0 before every call.
- `%rbx`, `%rbp`, and `%r12` to `%r15` must be preserved by the callee; everything else may be overwritten by any call. `cmini` uses only `%rbp` among those, and restores it.

## Sections

An assembly file is divided into sections, which the linker gathers into an executable: `.text` holds code, `.data` initialized variables, `.rodata` read-only data such as string literals. A label such as `main:` names an address; `.globl main` makes it visible to other files, which the C library's startup code needs in order to call `main`.
