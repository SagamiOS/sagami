.set MULTIBOOT2_MAGIC, 0xE85250D6
.set MULTIBOOT2_ARCH_I386, 0
#ifndef SAGAMI_BOOT_WIDTH
#define SAGAMI_BOOT_WIDTH 1024
#endif
#ifndef SAGAMI_BOOT_HEIGHT
#define SAGAMI_BOOT_HEIGHT 768
#endif
.set HEADER_LENGTH, multiboot2_header_end - multiboot2_header
.set CHECKSUM, -(MULTIBOOT2_MAGIC + MULTIBOOT2_ARCH_I386 + HEADER_LENGTH)

.section .multiboot
.align 8
multiboot2_header:
.long MULTIBOOT2_MAGIC
.long MULTIBOOT2_ARCH_I386
.long HEADER_LENGTH
.long CHECKSUM

.align 8
.short 1
.short 0
.long 12
.long 4

.align 8
.short 5
.short 0
.long 20
.long SAGAMI_BOOT_WIDTH
.long SAGAMI_BOOT_HEIGHT
.long 32

.align 8
.short 0
.short 0
.long 8
multiboot2_header_end:

.section .text
.global _start
.type _start, @function
_start:
    mov $stack_top, %esp
    push %ebx
    push %eax
    call kernel_main

.hang:
    cli
    hlt
    jmp .hang

.section .bss
.align 16
stack_bottom:
.skip 16384
stack_top:

.section .note.GNU-stack,"",@progbits
