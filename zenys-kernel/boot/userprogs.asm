; Вградените потребителски програми (компилират се от user/*.c в build/user/*.bin)
section .rodata
align 16
%macro PROG 1
  bin_%1: incbin %str(%1.bin)
  bin_%1_end:
  align 16
%endmacro
PROG hello
PROG counter
PROG spin
PROG primes
PROG crash
PROG mandel
PROG calc
PROG clock
PROG paint
PROG snake

n_hello:   db "hello", 0
n_counter: db "counter", 0
n_spin:    db "spin", 0
n_primes:  db "primes", 0
n_crash:   db "crash", 0
n_mandel:  db "mandel", 0

align 8
global user_programs
user_programs:
    dq n_hello,   bin_hello,   bin_hello_end - bin_hello
    dq n_counter, bin_counter, bin_counter_end - bin_counter
    dq n_spin,    bin_spin,    bin_spin_end - bin_spin
    dq n_primes,  bin_primes,  bin_primes_end - bin_primes
    dq n_crash,   bin_crash,   bin_crash_end - bin_crash
    dq n_mandel,  bin_mandel,  bin_mandel_end - bin_mandel
    dq 0, 0, 0
