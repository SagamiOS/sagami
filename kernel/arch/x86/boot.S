/* ============================================================
 * SagamiOS boot.S  —  Multiboot2 stub + Long Mode entry
 *
 * GRUB loads us in 32-bit protected mode.  This file:
 *   1. Emits the Multiboot2 header.
 *   2. Sets up minimal 4-level paging (identity map first 4 GiB).
 *   3. Enables Long Mode (IA-32e).
 *   4. Jumps to a 64-bit code segment and calls kernel_main.
 *
 * kernel_main(uintptr_t multiboot_magic, uintptr_t multiboot_info)
 * is called via the System V AMD64 ABI (rdi, rsi).
 * ============================================================ */

.set MULTIBOOT2_MAGIC,    0xE85250D6
.set MULTIBOOT2_ARCH_I386, 0

#ifndef SAGAMI_BOOT_WIDTH
#define SAGAMI_BOOT_WIDTH  1024
#endif
#ifndef SAGAMI_BOOT_HEIGHT
#define SAGAMI_BOOT_HEIGHT 768
#endif

.set HEADER_LENGTH, multiboot2_header_end - multiboot2_header
.set CHECKSUM, -(MULTIBOOT2_MAGIC + MULTIBOOT2_ARCH_I386 + HEADER_LENGTH)

/* ---- Multiboot2 header ---- */
.section .multiboot
.align 8
multiboot2_header:
    .long  MULTIBOOT2_MAGIC
    .long  MULTIBOOT2_ARCH_I386
    .long  HEADER_LENGTH
    .long  CHECKSUM

/* Module-alignment tag (type 6) */
.align 8
    .short 6
    .short 0
    .long  8

/* Framebuffer tag (type 5). Flags bit 0 marks the request optional:
 * on real hardware the preferred mode may not exist in the firmware
 * GOP/VBE mode list, and a required tag can make GRUB refuse to boot
 * instead of handing over the native mode it already selected. */
.align 8
    .short 5
    .short 1
    .long  20
    .long  SAGAMI_BOOT_WIDTH
    .long  SAGAMI_BOOT_HEIGHT
    .long  32

/* End tag (type 0) */
.align 8
    .short 0
    .short 0
    .long  8
multiboot2_header_end:

.section .data
.align 4
multiboot_magic_save: .long 0
multiboot_info_save:  .long 0
nx_supported:         .long 0

/* ============================================================
 * 32-bit entry — still in protected mode here
 * ============================================================ */
.section .text
.code32
.global _start
.type   _start, @function
_start:
    /* Do not rely on the bootloader's flag state: no IDT exists yet,
     * so a stray timer/keyboard IRQ here would triple-fault, and the
     * string instructions in the kernel assume DF = 0. */
    cli
    cld
    /* Save Multiboot2 registers to memory safely */
    movl %eax, multiboot_magic_save
    movl %ebx, multiboot_info_save

    /* ---- Verify CPUID supports extended leaves ---- */
    mov  $0x80000000, %eax
    cpuid
    cmp  $0x80000001, %eax
    jb   no_long_mode

    /* ---- Verify Long Mode is available ---- */
    mov  $0x80000001, %eax
    cpuid
    test $(1 << 29), %edx
    jz   no_long_mode
    /* NX (EDX bit 20) is optional: EFER.NXE must not be written on a
     * CPU without it, and Paging.cpp strips NX PTE bits to match. */
    test $(1 << 20), %edx
    jz   1f
    movl $1, nx_supported
1:
    /* ---- Verify PAE, FXSR and SSE (leaf 1 EDX bits 6, 24, 25) ---- */
    mov  $1, %eax
    cpuid
    test $(1 << 6), %edx
    jz   no_long_mode
    test $(1 << 24), %edx
    jz   no_long_mode
    test $(1 << 25), %edx
    jz   no_long_mode

    /* ---- Build 4-level page tables ---- */
    /* ------ PML4[0] → PDPT ------ */
    mov  $boot_pdpt, %eax
    or   $0x03, %eax            /* Present | Writable */
    mov  %eax, boot_pml4

    /* ------ PDPT[0..63] → PD[0..63] (each covers 1 GiB, total 64 GiB) ------ */
    mov  $boot_pds, %edi
    mov  $boot_pdpt, %ebx
    mov  $64, %ecx
1:  mov  %edi, %eax
    or   $0x03, %eax
    mov  %eax, (%ebx)
    movl $0x00, 4(%ebx)
    add  $4096, %edi
    add  $8, %ebx
    loop 1b

    /* ------ Fill PD[0..63]: 0..64 GiB in 2 MiB pages ------ */
    /* 64 PDs * 512 entries = 32768 entries */
    mov  $boot_pds, %edi
    xor  %eax, %eax
    xor  %edx, %edx
    mov  $32768, %ecx
1:  mov  %eax, (%edi)
    orl  $0x83, (%edi)          /* Present | Writable | PS */
    mov  %edx, 4(%edi)
    add  $0x200000, %eax
    adc  $0, %edx
    add  $8, %edi
    loop 1b

    /* ---- Load PML4 into CR3 ---- */
    mov  $boot_pml4, %eax
    mov  %eax, %cr3

    /* ---- Enable PAE and SSE in CR4 (PAE=bit 5, OSFXSR=bit 9, OSXMMEXCPT=bit 10) ---- */
    mov  %cr4, %eax
    or   $((1 << 5) | (1 << 9) | (1 << 10)), %eax
    mov  %eax, %cr4

    /* ---- Clear EM (bit 2) and set MP (bit 1) in CR0 for SSE ---- */
    mov  %cr0, %eax
    and  $0xFFFFFFFB, %eax
    or   $0x00000002, %eax
    mov  %eax, %cr0

    /* ---- Set EFER.SCE and EFER.LME, plus EFER.NXE when supported ---- */
    mov  $0xC0000080, %ecx
    rdmsr
    or   $((1 << 0) | (1 << 8)), %eax
    cmpl $0, nx_supported
    je   1f
    or   $(1 << 11), %eax
1:  wrmsr

    /* ---- Enable paging → activates Long Mode ---- */
    mov  %cr0, %eax
    or   $(1 << 31), %eax
    mov  %eax, %cr0

    /* ---- Load 64-bit GDT and far-jump to 64-bit code ---- */
    lgdt boot_gdt64_ptr
    ljmp $0x08, $long_mode_entry

no_long_mode:
    cli
    hlt
    jmp no_long_mode

/* ============================================================
 * 64-bit entry
 * ============================================================ */
.code64
long_mode_entry:
    /* Set up data segments */
    mov  $0x10, %ax
    mov  %ax, %ds
    mov  %ax, %es
    mov  %ax, %fs
    mov  %ax, %gs
    mov  %ax, %ss

    /* Set 64-bit stack */
    mov  $stack_top, %rsp

    /* Default x87/SSE state (MXCSR exceptions masked) */
    fninit
    pushq $0x1F80
    ldmxcsr (%rsp)
    popq %rax

    /* Load saved Multiboot2 registers into rdi/rsi */
    movl multiboot_magic_save(%rip), %edi
    movl multiboot_info_save(%rip), %esi

    call kernel_main

.hang:
    cli
    hlt
    jmp .hang

/* ============================================================
 * Minimal 64-bit GDT (used only for the long-mode jump)
 * The kernel will install its own GDT via initializeGdt().
 * ============================================================ */
.section .data
.align 8
boot_gdt64:
    .quad 0x0000000000000000   /* [0] null */
    .quad 0x00AF9A000000FFFF   /* [1] 64-bit kernel code: L=1, P=1, DPL=0, type=0xA */
    .quad 0x00CF92000000FFFF   /* [2] 64-bit kernel data: P=1, W=1, DPL=0 */
boot_gdt64_end:

.align 4
boot_gdt64_ptr:
    .short boot_gdt64_end - boot_gdt64 - 1
    .long  boot_gdt64

/* ============================================================
 * Page tables (aligned to 4 KiB)
 * ============================================================ */
.section .bss
.align 4096
boot_pml4:   .skip 4096
boot_pdpt:   .skip 4096
boot_pds:    .skip 4096 * 64

/* ============================================================
 * Kernel stack
 * ============================================================ */
.align 16
stack_bottom:
    .skip 65536     /* 64 KiB stack */
stack_top:

.section .note.GNU-stack,"",@progbits
