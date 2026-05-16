.section .text
.global enterUserMode
.type enterUserMode, @function
enterUserMode:
    mov 4(%esp), %eax
    mov 0(%eax), %ecx
    mov 4(%eax), %edx

    cli
    mov $0x23, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs

    push $0x23
    push %edx
    pushf
    pop %eax
    or $0x200, %eax
    push %eax
    push $0x1B
    push %ecx
    iret

.section .note.GNU-stack,"",@progbits
