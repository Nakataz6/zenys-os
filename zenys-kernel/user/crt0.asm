; Начало на всяка потребителска програма: вика main() и после exit()
bits 64
section .text.start
global _start
extern main
_start:
    call main
    mov rdi, rax
    mov rax, 0          ; SYS_EXIT
    int 0x80
.hang:
    jmp .hang
