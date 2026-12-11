/* MinGW i386 cdecl. */
#if !defined(__i386__) || !defined(_WIN32)
#error The pixel assembly requires a 32-bit x86 Windows toolchain
#endif

    .text
    .p2align 4
    .globl _tb_x86_move_words
_tb_x86_move_words:
    pushl %esi
    pushl %edi
    movl 12(%esp), %edi           /* dst */
    movl 16(%esp), %esi           /* src */
    movl 20(%esp), %ecx           /* dword count */
    testl %ecx, %ecx
    jz .Lmove_done
    movl %edi, %eax
    subl %esi, %eax
    jz .Lmove_done
    jb .Lmove_forward            /* dst < src */
    shrl $2, %eax
    cmpl %ecx, %eax
    jae .Lmove_forward           /* dst starts after src range */
    cmpl $64, %eax
    jae .Lmove_blocks
    leal -4(%esi,%ecx,4), %esi
    leal -4(%edi,%ecx,4), %edi
    std
    rep movsl
    cld                          /* cdecl requires DF clear on return */
    jmp .Lmove_done
/* Walk overlapping ranges from end to start. Each block is at most the
 * distance between the pointers, so its source and destination are disjoint. */
.Lmove_blocks:
    pushl %ebx
    movl %eax, %edx               /* block limit in dwords */
    movl %ecx, %eax               /* remaining dwords */
    leal (%esi,%ecx,4), %esi
    leal (%edi,%ecx,4), %edi
.Lmove_block:
    movl %edx, %ecx
    cmpl %eax, %ecx
    cmova %eax, %ecx
    subl %ecx, %eax
    leal (,%ecx,4), %ebx
    subl %ebx, %esi
    subl %ebx, %edi
    rep movsl
    subl %ebx, %esi
    subl %ebx, %edi
    testl %eax, %eax
    jnz .Lmove_block
    popl %ebx
    jmp .Lmove_done
.Lmove_forward:
    rep movsl                    /* DF is clear on cdecl entry */
.Lmove_done:
    popl %edi
    popl %esi
    ret

#ifdef TB_USE_MMX
    .p2align 4
    .globl _tb_mmx_blend_scanline
_tb_mmx_blend_scanline:
    pushl %ebx
    pushl %esi
    pushl %edi
    movl 16(%esp), %edi           /* dst */
    movl 20(%esp), %esi           /* coverage */
    movl 24(%esp), %ecx           /* width */
    testl %ecx, %ecx
    jle .Lblend_done
    movl 28(%esp), %ebx
    andl $0x00ffffff, %ebx        /* src RGB, alpha comes from destination */

    /* Do not enter MMX state for fully transparent rows. */
.Lskip:
    movzbl (%esi), %eax
    testl %eax, %eax
    jnz .Lblend_init
    addl $4, %edi
    incl %esi
    decl %ecx
    jnz .Lskip
    jmp .Lblend_done
.Lblend_init:
    pxor %mm7, %mm7
    movd %ebx, %mm4
    punpcklbw %mm7, %mm4          /* B,G,R,0 as words */
    movq .Lcoeff_255, %mm6
    movq .Lcoeff_128, %mm5
    jmp .Lcovered
.Lblend_loop:
    movzbl (%esi), %eax
    testl %eax, %eax
    jz .Ladvance
.Lcovered:
    cmpl $255, %eax
    je .Lopaque
    movd %eax, %mm1
    punpcklwd %mm1, %mm1
    punpckldq %mm1, %mm1          /* four copies of coverage */
    movq %mm6, %mm2
    psubw %mm1, %mm2              /* 255 - coverage */
    movl (%edi), %edx
    movd %edx, %mm0
    punpcklbw %mm7, %mm0
    pmullw %mm2, %mm0
    pmullw %mm4, %mm1
    paddw %mm1, %mm0
    paddw %mm5, %mm0              /* t = src*a + dst*(255-a) + 128 */
    movq %mm0, %mm2
    psrlw $8, %mm2
    paddw %mm2, %mm0
    psrlw $8, %mm0                /* (t + (t >> 8)) >> 8 */
    packuswb %mm7, %mm0
    movd %mm0, %eax
    andl $0x00ffffff, %eax
    jmp .Lstore
.Lopaque:
    movl (%edi), %edx
    movl %ebx, %eax
.Lstore:
    andl $0xff000000, %edx
    orl %edx, %eax
    movl %eax, (%edi)
.Ladvance:
    addl $4, %edi
    incl %esi
    decl %ecx
    jnz .Lblend_loop
    emms                          /* restore x87 tags before returning */
.Lblend_done:
    popl %edi
    popl %esi
    popl %ebx
    ret

    .section .rdata,"dr"
    .p2align 3
.Lcoeff_255:
    .word 255,255,255,255
.Lcoeff_128:
    .word 128,128,128,128
#endif
