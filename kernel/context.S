.text
.global arch_context_switch
.type arch_context_switch, @function
/* void arch_context_switch(uint64_t *old_rsp, uint64_t new_rsp)
 * Save the SysV callee-saved registers, switch stacks, restore, and return.
 */
arch_context_switch:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, (%rdi)
    movq %rsi, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
.size arch_context_switch, .-arch_context_switch
.section .note.GNU-stack,"",@progbits
