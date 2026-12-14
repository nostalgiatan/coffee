/* Linux freestanding thread entry. clone starts the child on a fresh
 * stack, so no Coffee frame can straddle this call. Its only argument is
 * the pointer saved at the new stack top. The child never calls libc.
 * CLONE_VM | FS | FILES | SIGHAND | THREAD | SYSVSEM | PARENT_SETTID |
 * CHILD_CLEARTID. The kernel publishes and clears the same 32-bit word. */
#define THREAD_FLAGS 0x350f00
.text
.hidden cfjit_apply_range
.hidden cfjit_start_thread
.hidden cfjit_thread_id
.globl cfjit_start_thread
.globl cfjit_thread_id
cfjit_start_thread:
#if defined(__x86_64__)
    mov %rdx, -16(%rdi)
    mov %rsi, %r10
    mov %rsi, %rdx
    lea -16(%rdi), %rsi
    mov $THREAD_FLAGS, %edi
    xor %r8d, %r8d
    mov $56, %eax
    syscall
    test %rax, %rax
    jnz 1f
    mov (%rsp), %rdi
    call cfjit_apply_range
    xor %edi, %edi
    mov $60, %eax
    syscall
    ud2
1:  ret
cfjit_thread_id:
    mov (%rdi), %eax
    ret
#elif defined(__aarch64__)
    str x2, [x0, #-16]!
    mov x4, x1
    mov x2, x1
    mov x1, x0
    mov x0, #(THREAD_FLAGS & 65535)
    movk x0, #(THREAD_FLAGS >> 16), lsl #16
    mov x3, xzr
    mov x8, #220
    svc #0
    cbnz x0, 1f
    ldr x0, [sp]
    bl cfjit_apply_range
    mov x0, xzr
    mov x8, #93
    svc #0
    brk #0
1:  ret
cfjit_thread_id:
    ldar w0, [x0]
    ret
#elif defined(__riscv) && __riscv_xlen == 64
    .option norelax
    sd a2, -16(a0)
    mv a4, a1
    mv a2, a1
    addi a1, a0, -16
    li a0, THREAD_FLAGS
    li a3, 0
    li a7, 220
    ecall
    bnez a0, 1f
    ld a0, 0(sp)
    call cfjit_apply_range
    li a0, 0
    li a7, 93
    ecall
    unimp
1:  ret
cfjit_thread_id:
    lwu a0, 0(a0)
    fence r, rw
    ret
#else
#error Unsupported Coffee Linux architecture
#endif
.section .note.GNU-stack,"",%progbits
