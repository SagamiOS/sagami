/* ============================================================
 * user_mode.S  —  64-bit ring 3 entry
 * ============================================================ */
.section .text
.code64
.global enterUserMode
.type enterUserMode, @function
enterUserMode:
    /* rdi = pointer to UserModeContext { uintptr_t entry; uintptr_t stack; } */
    movq 0(%rdi), %rcx      /* entry point */
    movq 8(%rdi), %rdx      /* stack pointer */

    cli
    mov $0x23, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs

    pushq $0x23            /* SS (RPL=3, selector 0x20 | 3) */
    pushq %rdx             /* RSP */
    pushf                  /* RFLAGS */
    popq %rax
    orq $0x200, %rax       /* IF = 1 */
    pushq %rax             /* RFLAGS */
    pushq $0x1B            /* CS (RPL=3, selector 0x18 | 3) */
    pushq %rcx             /* RIP */
    iretq

.section .note.GNU-stack,"",@progbits
