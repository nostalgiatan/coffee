OUTPUT_FORMAT(binary)
SECTIONS
{
    . = 0x100000;
    .boot : { *(.boot) }
    .text : { *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }

    /* Identity-map the first 2 MiB with one large page. */
    .tables ALIGN(4096) : {
        pml4 = .; QUAD(pdpt + 3)
        . = ALIGN(4096);
        pdpt = .; QUAD(pd + 3)
        . = ALIGN(4096);
        pd = .; QUAD(0x83)
        . = ALIGN(4096);
    }
    image_end = .;
    .bss (NOLOAD) : {
        *(.bss .bss.*)
        . = ALIGN(16) + 16384;
        stack_top = .;
    }
    ASSERT(stack_top <= 0x200000, "Multiboot image exceeds identity map")
}
