; Входни точки на прекъсванията:
;   0-31  изключения на процесора, 32-47 хардуерни IRQ, 128 (0x80) системни извиквания.
; isr_handler връща указател към регистрите, с които да продължим –
; така планировчикът превключва между задачите (смяна на стека).
bits 64
extern isr_handler
global isr_stub_table, isr_syscall

%macro ISR_NOERR 1
isr%1:
    push 0
    push %1
    jmp isr_common
%endmacro

%macro ISR_ERR 1
isr%1:
    push %1
    jmp isr_common
%endmacro

section .text
%assign i 0
%rep 48
  %if i = 8 || (i >= 10 && i <= 14) || i = 17 || i = 21 || i = 29 || i = 30
    ISR_ERR i
  %else
    ISR_NOERR i
  %endif
  %assign i i+1
%endrep

isr_syscall:
    push 0
    push 128
    jmp isr_common

isr_common:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov rdi, rsp                 ; указател към struct regs
    cld
    call isr_handler
    mov rsp, rax                 ; регистрите на задачата, която продължава
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16                  ; номер на прекъсването + код на грешка
    iretq

section .rodata
isr_stub_table:
%assign i 0
%rep 48
    dq isr %+ i
  %assign i i+1
%endrep
