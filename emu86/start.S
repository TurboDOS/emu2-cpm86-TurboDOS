/* Entry point: aligns the stack, clears .bss and calls main(). */
    .section .text.init, "ax", @progbits
    .global _start
_start:
#if defined(__x86_64__)
    andq    $-16, %rsp
    movq    $__bss_start, %rdi
    movq    $__bss_end, %rcx
    subq    %rdi, %rcx
    xorl    %eax, %eax
    rep stosb
    call    main
1:  jmp     1b
#elif defined(__riscv)
    .option push
    .option norelax
    la      gp, __global_pointer$
    .option pop
    andi    sp, sp, -16
    la      t0, __bss_start
    la      t1, __bss_end
1:  bgeu    t0, t1, 2f
    sb      zero, 0(t0)
    addi    t0, t0, 1
    j       1b
2:  call    main
3:  j       3b
#endif

    .section .note.GNU-stack, "", @progbits
