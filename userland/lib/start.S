.section .text
.code64
.global _start
.type _start, @function
_start:
    call main
    mov %rax, %rbx
    mov $1, %rax
    syscall
.hang:
    jmp .hang

.section .note.GNU-stack,"",@progbits
