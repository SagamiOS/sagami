.section .text
.global _start
.type _start, @function
_start:
    call main
    mov %eax, %ebx
    mov $1, %eax
    syscall
.hang:
    jmp .hang

.section .note.GNU-stack,"",@progbits
