/* ============================================================
 * interrupts.S  —  64-bit IDT handlers & context saving
 * ============================================================ */
.section .text
.code64

.global idtLoad
.type idtLoad, @function
idtLoad:
    /* rdi = pointer to IdtPointer { uint16_t limit; uint64_t base; } */
    lidt (%rdi)
    ret

.macro ISR_NOERR number
.global isr\number
isr\number:
    cli
    pushq $0
    pushq $\number
    jmp interruptCommon
.endm

.macro ISR_ERR number
.global isr\number
isr\number:
    cli
    pushq $\number
    jmp interruptCommon
.endm

.macro IRQ number vector
.global irq\number
irq\number:
    cli
    pushq $0
    pushq $\vector
    jmp interruptCommon
.endm

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR 8
ISR_NOERR 9
ISR_ERR 10
ISR_ERR 11
ISR_ERR 12
ISR_ERR 13
ISR_ERR 14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR 17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_NOERR 30
ISR_NOERR 31
ISR_NOERR 128
ISR_NOERR 255

IRQ 0 32
IRQ 1 33
IRQ 2 34
IRQ 3 35
IRQ 4 36
IRQ 5 37
IRQ 6 38
IRQ 7 39
IRQ 8 40
IRQ 9 41
IRQ 10 42
IRQ 11 43
IRQ 12 44
IRQ 13 45
IRQ 14 46
IRQ 15 47

/* Vectors 8, 10-14, 17 and 21 push an error code in hardware, so
 * ISR_ERR must not push a dummy. All other vectors use ISR_NOERR so
 * InterruptFrame always has the same layout. */
interruptCommon:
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

    /* Save x87/SSE state below the frame. The FXSAVE area pointer is
     * stored in the slot immediately below the frame so the resume
     * path can find it from the frame pointer alone, including after
     * a task switch. 544 bytes: 512 for FXSAVE, 16 for alignment,
     * 16 for the pointer slot and padding. */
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
