/* ============================================================
 * gdt_load.S  —  64-bit GDT/TSS loader
 * ============================================================ */
.section .text
.code64

.global gdtLoad
.type   gdtLoad, @function
gdtLoad:
    /* rdi = pointer to GdtPointer { uint16_t limit; uint64_t base; } */
    lgdt (%rdi)
    /* Reload data segments with kernel data selector 0x10 */
    mov  $0x10, %ax
    mov  %ax, %ds
    mov  %ax, %es
    mov  %ax, %fs
    mov  %ax, %gs
    mov  %ax, %ss
    /* Far-return trick to reload CS with selector 0x08 */
    pushq $0x08
    lea  .flush(%rip), %rax
    pushq %rax
    lretq
.flush:
    ret

.global tssLoad
.type   tssLoad, @function
tssLoad:
    /* rdi = selector (uint16_t, zero-extended) */
    ltr  %di
    ret

.section .note.GNU-stack,"",@progbits
