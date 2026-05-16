.section .user_test,"ax",@progbits
.global userTestStart
.type userTestStart, @function
userTestStart:
    mov $2, %eax
    mov $1, %ebx
    int $0x80
    mov $1, %eax
    int $0x80
.hang:
    jmp .hang

.global userTestEnd
userTestEnd:

.section .note.GNU-stack,"",@progbits
