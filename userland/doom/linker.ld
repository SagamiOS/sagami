ENTRY(_start)

/* Same base as userland/init/linker.ld. The heap arena lives in .bss
 * (shim/libc.c), so the ELF file stays small while the loaded image
 * is ~41 MiB; the kernel ELF loader caps one segment at 64 MiB and
 * the user window at 66 MiB. The display backbuffer is mapped at
 * 0x43000000 by the platform layer, above this image. */
SECTIONS
{
    . = 0x40000000;

    .text : ALIGN(4K)
    {
        *(.text)
        *(.text.*)
    }

    .rodata : ALIGN(4K)
    {
        *(.rodata)
        *(.rodata.*)
    }

    .data : ALIGN(4K)
    {
        *(.data)
        *(.data.*)
    }

    .bss : ALIGN(4K)
    {
        *(COMMON)
        *(.bss)
        *(.bss.*)
    }
}
