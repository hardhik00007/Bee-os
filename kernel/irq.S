.text
.extern timer_irq_handler
.extern keyboard_irq_handler

.macro SAVE_REGS
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
.endm

.macro RESTORE_REGS
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax
.endm

.global irq0_stub
.type irq0_stub, @function
irq0_stub:
    cld
    SAVE_REGS
    movq %rsp, %r12
    andq $-16, %rsp
    call timer_irq_handler
    movq %r12, %rsp
    RESTORE_REGS
    iretq

.global irq1_stub
.type irq1_stub, @function
irq1_stub:
    cld
    SAVE_REGS
    movq %rsp, %r12
    andq $-16, %rsp
    call keyboard_irq_handler
    movq %r12, %rsp
    RESTORE_REGS
    iretq

.section .note.GNU-stack,"",@progbits

.text
.extern exception_handler

.macro EXC_NOERR num
.global exception_\num\()_stub
exception_\num\()_stub:
    pushq $0
    pushq $\num
    jmp exception_common
.endm

.macro EXC_ERR num
.global exception_\num\()_stub
exception_\num\()_stub:
    pushq $\num
    jmp exception_common
.endm

EXC_NOERR 0
EXC_NOERR 1
EXC_NOERR 2
EXC_NOERR 3
EXC_NOERR 4
EXC_NOERR 5
EXC_NOERR 6
EXC_NOERR 7
EXC_ERR   8
EXC_NOERR 9
EXC_ERR   10
EXC_ERR   11
EXC_ERR   12
EXC_ERR   13
EXC_ERR   14
EXC_NOERR 15
EXC_NOERR 16
EXC_ERR   17
EXC_NOERR 18
EXC_NOERR 19
EXC_NOERR 20
EXC_ERR   21
EXC_NOERR 22
EXC_NOERR 23
EXC_NOERR 24
EXC_NOERR 25
EXC_NOERR 26
EXC_NOERR 27
EXC_NOERR 28
EXC_ERR   29
EXC_ERR   30
EXC_NOERR 31

.type exception_common, @function
exception_common:
    cli
    cld
    SAVE_REGS
    movq 120(%rsp), %rdi
    movq 128(%rsp), %rsi
    movq %rsp, %r12
    andq $-16, %rsp
    call exception_handler
1:
    hlt
    jmp 1b

.section .rodata
.global exception_stub_table
exception_stub_table:
    .quad exception_0_stub,  exception_1_stub,  exception_2_stub,  exception_3_stub
    .quad exception_4_stub,  exception_5_stub,  exception_6_stub,  exception_7_stub
    .quad exception_8_stub,  exception_9_stub,  exception_10_stub, exception_11_stub
    .quad exception_12_stub, exception_13_stub, exception_14_stub, exception_15_stub
    .quad exception_16_stub, exception_17_stub, exception_18_stub, exception_19_stub
    .quad exception_20_stub, exception_21_stub, exception_22_stub, exception_23_stub
    .quad exception_24_stub, exception_25_stub, exception_26_stub, exception_27_stub
    .quad exception_28_stub, exception_29_stub, exception_30_stub, exception_31_stub

.section .note.GNU-stack,"",@progbits
