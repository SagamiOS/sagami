.section .user_test,"ax",@progbits
.code64
.global userTestStart
.type userTestStart, @function
userTestStart:
    mov $2, %rax
    mov $1, %rbx
    int $0x80
    mov $1, %rax
    int $0x80
.hang:
    jmp .hang

.global userTestEnd
userTestEnd:

.section .note.GNU-stack,"",@progbits
