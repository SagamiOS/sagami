.section .text
.code64
.global _start
.type _start, @function
_start:
    mov (%rsp), %rdi
    lea 8(%rsp), %rsi
    call main
    mov %rax, %rbx
    mov $1, %rax
    syscall
.hang:
    jmp .hang

.section .note.GNU-stack,"",@progbits
