/* A program for TurboDOS-Zig: loaded at 4 MB, with its base page at 4 KB. */
ENTRY(_start)
PROVIDE(kernel_page = 0x1000);

SECTIONS
{
    . = 0x00400000;
    .text : ALIGN(16) { KEEP(*(.text.init)) *(.text .text.*) }
    .rodata : ALIGN(4096) { *(.rodata .rodata.* .srodata .srodata.*) }
    .data : ALIGN(4096)
    {
        PROVIDE(__global_pointer$ = . + 0x800);
        *(.data .data.* .sdata .sdata.*)
    }
    .bss (NOLOAD) : ALIGN(16)
    {
        __bss_start = .;
        *(.sbss .sbss.* .bss .bss.* COMMON)
        . = ALIGN(16);
        __bss_end = .;
    }
    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) *(.riscv.attributes) }
}
