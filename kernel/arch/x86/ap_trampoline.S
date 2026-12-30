/* ============================================================
 * SagamiOS ap_trampoline.S — AP startup trampoline
 *
 * The blob between ap_trampoline_start and ap_trampoline_end is copied
 * verbatim by Smp.cpp to physical 0x8000 (below 1 MiB, inside the range
 * PhysicalMemory reserves, so the frame allocator never hands it out).
 * A STARTUP IPI with vector 0x08 makes the AP begin here in 16-bit real
 * mode with CS = 0x0800, IP = 0. The trampoline walks the AP through
 * protected mode into long mode on the page tables / GDT / IDT the BSP
 * recorded in the data block, then calls the C++ entry point.
 *
 * Because the copy destination is fixed, the blob is written against
 * absolute addresses based at 0x8000 (AP_BASE). Smp.cpp reads the same
 * value back from the ap_trampoline_address symbol, so changing the
 * base here is enough; the data-block offsets below must stay in sync
 * with the ApTrampolineData struct in Smp.cpp (static_asserts there pin
 * the C++ side).
 *
 * Data block (offset 0x400 from AP_BASE):
 *   +0x00  u64 cr3            page-table root to load
 *   +0x08  u64 cr4            CR4 value to load (PAE/SSE/SMEP/SMAP as BSP)
 *   +0x10  u64 stack_top      AP kernel stack top (16-byte aligned)
 *   +0x18  u64 entry          C++ entry, called with rdi = ap_index
 *   +0x20  u32 ap_index
 *   +0x24  u32 started        set to 1 by the first trampoline insns
 *   +0x28  u64 reserved
 *   +0x30  gdt_ptr            u16 limit, u64 base (packed, lgdt operand)
 *   +0x40  idt_ptr            u16 limit, u64 base (packed, lidt operand)
 * ============================================================ */

.set AP_BASE, 0x8000
.set AP_DATA, AP_BASE + 0x400

/* Absolute symbol carrying the copy destination to Smp.cpp. */
.global ap_trampoline_address
ap_trampoline_address = AP_BASE

.section .text
.balign 16
.global ap_trampoline_start
.global ap_trampoline_end
ap_trampoline_start:

/* ---- 16-bit real mode entry (CS = AP_BASE >> 4, IP = 0) ---- */
.code16
    cli
    cld
    mov  %cs, %ax
    mov  %ax, %ds
    mov  %ax, %es
    mov  %ax, %ss
    /* Temporary stack inside the trampoline page; the blob (code plus
     * data block) stays well below this offset. */
    mov  $0x0FF0, %sp
    /* Tell the BSP this AP is running, so it does not send a second
     * STARTUP IPI that would restart us. DS base is AP_BASE here. */
    movl $1, 0x424

    /* Load the trampoline's own 32-bit GDT (base is absolute). */
    lgdt %cs:(ap_gdt32_ptr - ap_trampoline_start)

    /* Enter protected mode (paging still off). */
    mov  %cr0, %eax
    or   $1, %eax               /* PE */
    mov  %eax, %cr0

    /* Far jump to the 32-bit code segment. Hand-encoded because the
     * target is a 32-bit absolute address (AP_BASE + offset). */
    .byte 0x66, 0xEA
    .long AP_BASE + (ap_pm_entry - ap_trampoline_start)
    .word 0x08                  /* trampoline code32 selector */

/* ---- 32-bit protected mode ---- */
.code32
ap_pm_entry:
    mov  $0x10, %ax             /* trampoline data32 selector */
    mov  %ax, %ds
    mov  %ax, %es
    mov  %ax, %fs
    mov  %ax, %gs
    mov  %ax, %ss
    mov  $(AP_BASE + 0x0FF0), %esp

    /* Switch to the kernel GDT recorded by the BSP. Its base must be
     * below 4 GiB (checked in Smp.cpp); the 32-bit lgdt reads the
     * limit and the low 32 bits of the base from the packed operand. */
    lgdt AP_DATA + 0x30

    /* CR4 as the BSP had it (PAE, OSFXSR, OSXMMEXCPT, and SMEP/SMAP
     * when the BSP had already enabled them). */
    mov  AP_DATA + 0x08, %eax
    mov  %eax, %cr4

    /* Page tables recorded by the BSP (identity mapped). */
    mov  AP_DATA + 0x00, %eax
    mov  %eax, %cr3

    /* EFER: SCE | LME, plus NXE only when the CPU supports NX
     * (CPUID 0x80000001 EDX bit 20), matching boot.S. */
    mov  $0x80000001, %eax
    cpuid
    mov  %edx, %ebx
    mov  $0xC0000080, %ecx
    rdmsr
    or   $((1 << 0) | (1 << 8)), %eax
    test $(1 << 20), %ebx
    jz   1f
    or   $(1 << 11), %eax
1:  wrmsr

    /* CR0: MP set, EM clear (SSE), WP set, PG set -> long mode active
     * once CS is a 64-bit descriptor. */
    mov  %cr0, %eax
    and  $~((1 << 2)), %eax     /* clear EM */
    or   $((1 << 1) | (1 << 16) | (1 << 31)), %eax
    mov  %eax, %cr0

    /* Far jump into the kernel 64-bit code segment (selector 0x08 in
     * the kernel GDT). Still executing from the trampoline page, which
     * the identity map covers. */
    ljmp $0x08, $(AP_BASE + (ap_lm_entry - ap_trampoline_start))

/* ---- 64-bit long mode ---- */
.code64
ap_lm_entry:
    mov  $0x10, %ax             /* kernel data selector */
    mov  %ax, %ds
    mov  %ax, %es
    mov  %ax, %fs
    mov  %ax, %gs
    mov  %ax, %ss

    /* AP IDT recorded by the BSP (minimal gates built in Smp.cpp;
     * the real kernel IDT is installed later and only on the BSP). */
    lidt AP_DATA + 0x40

    /* Default x87/SSE state, as in boot.S. */
    fninit
    pushq $0x1F80
    ldmxcsr (%rsp)
    popq %rax

    /* Switch to the AP's own kernel stack and call the C++ entry with
     * rdi = ap_index. stack_top is 16-byte aligned, so the call leaves
     * rsp % 16 == 8 at entry, as the SysV ABI expects. */
    mov  AP_DATA + 0x10, %rsp
    mov  AP_DATA + 0x20, %edi
    mov  AP_DATA + 0x18, %rax
    call *%rax

    /* The C++ entry is not expected to return. */
1:  cli
    hlt
    jmp  1b

/* ---- Trampoline 32-bit GDT ---- */
.balign 8
ap_gdt32:
    .quad 0x0000000000000000    /* null */
    .quad 0x00CF9A000000FFFF    /* code32: base 0, limit 4 GiB, DPL 0 */
    .quad 0x00CF92000000FFFF    /* data32: base 0, limit 4 GiB, DPL 0 */
ap_gdt32_end:

ap_gdt32_ptr:
    .word ap_gdt32_end - ap_gdt32 - 1
    .long AP_BASE + (ap_gdt32 - ap_trampoline_start)

    /* Pad up to the data block; Smp.cpp overwrites it after copying. */
    .org ap_trampoline_start + 0x400
    .skip 0x50
ap_trampoline_end:

/* ============================================================
 * Minimal AP interrupt stubs (normal kernel text, not copied).
 * Smp.cpp points every gate of the AP IDT at apExceptionStub except
 * the spurious vector, which uses apSpuriousStub.
 * ============================================================ */
.code64
.global apExceptionStub
.type   apExceptionStub, @function
apExceptionStub:
    /* An exception on a parked AP has no recovery path yet; stop this
     * CPU instead of triple-faulting the machine. */
    cli
1:  hlt
    jmp  1b

.global apSpuriousStub
.type   apSpuriousStub, @function
apSpuriousStub:
    iretq

.section .note.GNU-stack,"",@progbits
