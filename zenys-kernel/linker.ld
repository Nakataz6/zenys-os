ENTRY(_start)

SECTIONS {
    . = 1M;

    .boot   : { KEEP(*(.multiboot_header)) }
    .text   : { *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data   : { *(.data .data.*) }
    .bss    : { *(COMMON) *(.bss .bss.*) }

    . = ALIGN(4096);
    kernel_end = .;

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
