.section .text
.global gdtLoad
.type gdtLoad, @function
gdtLoad:
    mov 4(%esp), %eax
    lgdt (%eax)
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    ljmp $0x08, $.flush
.flush:
    ret

.global tssLoad
.type tssLoad, @function
tssLoad:
    mov 4(%esp), %ax
    ltr %ax
    ret

.section .note.GNU-stack,"",@progbits
