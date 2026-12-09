ENTRY(_start)

SECTIONS {
    . = 1M;

    .boot   : { KEEP(*(.multiboot_header)) }
    .text   : { *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data   : { *(.data .data.*) }
    .bss    : { *(COMMON) *(.bss .bss.*) }

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
