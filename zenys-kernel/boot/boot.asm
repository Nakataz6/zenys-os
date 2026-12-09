; Zenys – начален код. GRUB ни зарежда (Multiboot2) в 32-битов режим.
; Тук правим таблици на страниците, включваме 64-битов (long) режим и викаме kmain().

MB2_MAGIC equ 0xE85250D6

section .multiboot_header
align 8
header_start:
    dd MB2_MAGIC
    dd 0                                   ; архитектура: i386
    dd header_end - header_start
    dd 0x100000000 - (MB2_MAGIC + (header_end - header_start))
    dw 0, 0                                ; крайен таг
    dd 8
header_end:

section .bss
align 4096
p4_table:   resb 4096
p3_table:   resb 4096
p2_table:   resb 4096
stack_bottom:
            resb 16384
stack_top:

section .rodata
gdt64:
    dq 0
.code: equ $ - gdt64
    dq (1<<43) | (1<<44) | (1<<47) | (1<<53)   ; 64-битов код сегмент
.data: equ $ - gdt64
    dq (1<<41) | (1<<44) | (1<<47)             ; данни
.ptr:
    dw $ - gdt64 - 1
    dq gdt64

section .text
bits 32
global _start
_start:
    mov esp, stack_top
    mov edi, ebx                 ; адрес на Multiboot2 информацията -> 1-ви аргумент на kmain

    ; Идентично картографиране на първия 1 GiB с 2 MiB страници
    mov eax, p3_table
    or eax, 0b11
    mov [p4_table], eax
    mov eax, p2_table
    or eax, 0b11
    mov [p3_table], eax
    xor ecx, ecx
.map_p2:
    mov eax, 0x200000
    mul ecx
    or eax, 0b10000011           ; present | writable | huge
    mov [p2_table + ecx*8], eax
    inc ecx
    cmp ecx, 512
    jne .map_p2

    mov eax, p4_table
    mov cr3, eax
    mov eax, cr4
    or eax, 1 << 5               ; PAE
    mov cr4, eax
    mov ecx, 0xC0000080          ; EFER MSR
    rdmsr
    or eax, 1 << 8               ; Long Mode Enable
    wrmsr
    mov eax, cr0
    or eax, 1 << 31              ; Paging
    mov cr0, eax

    lgdt [gdt64.ptr]
    jmp gdt64.code:long_mode_start

bits 64
extern kmain
long_mode_start:
    mov ax, gdt64.data
    mov ss, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    call kmain
.hang:
    cli
    hlt
    jmp .hang
