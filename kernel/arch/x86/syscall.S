/* ============================================================
 * syscall.S — SYSCALL instruction entry
 *
 * Builds the same InterruptFrame the interrupt stub builds, so
 * interruptDispatch and the scheduler do not care which entry was
 * used. Return is always through the interrupt stub's iretq path,
 * which also handles task switches made during the call.
 *
 * GS points at the per-CPU block while in the kernel:
 *   %gs:0  kernel stack top
 *   %gs:8  saved user stack pointer
 * User mode runs with GS base 0. interruptDispatch keeps the
 * g_kernel_gs flag in sync when it resumes a user frame.
 * ============================================================ */
.section .text
.code64

.global syscallEntry
.type syscallEntry, @function
syscallEntry:
    swapgs
    movb $1, g_kernel_gs(%rip)
    movq %rsp, %gs:8
    movq %gs:0, %rsp

    /* CPU frame, as iretq expects it */
    pushq $0x1B            /* SS: user data, RPL 3 */
    pushq %gs:8            /* RSP: user stack */
    pushq %r11             /* RFLAGS saved by SYSCALL */
    pushq $0x23            /* CS: user code, RPL 3 */
    pushq %rcx             /* RIP saved by SYSCALL */
    pushq $0               /* error code */
    pushq $0x80            /* vector */

    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    /* FXSAVE area below the frame, same layout as interrupts.S */
    movq %rsp, %rbx
    subq $544, %rsp
    andq $-16, %rsp
    fxsave64 (%rsp)
    movq %rsp, -8(%rbx)

    movq %rbx, %rdi
    call interruptDispatch
    movq %rax, %rsp

    movq -8(%rsp), %rax
    fxrstor64 (%rax)

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax
    addq $16, %rsp
    iretq

.section .note.GNU-stack,"",@progbits
