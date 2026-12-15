// Position independent AArch32 trampoline. No stack, literal pool or calls.
// Executed from 8 MiB: both original code and page tables may be overwritten.
.syntax unified
.arm
.section .text.chain_stub,"ax",%progbits
.balign 4
.global chain_stub_start,chain_stub_end
chain_stub_start:
    cpsid if
    mov r8,r0
    mov r9,r1
    mov r10,r2
    // Discover and clean/invalidate every data/unified cache by set/way.
    dsb sy
    mrc p15,1,r0,c0,c0,1 // CLIDR
    mov r7,#0
1:
    add r1,r7,r7,lsl #1
    mov r2,r0,lsr r1
    and r2,r2,#7
    cmp r2,#2
    blt 5f
    cmp r2,#4
    bgt 5f
    mov r1,r7,lsl #1
    mcr p15,2,r1,c0,c0,0 // CSSELR
    isb
    mrc p15,1,r2,c0,c0,0 // CCSIDR
    and r3,r2,#7
    add r3,r3,#4
    ubfx r4,r2,#3,#10
    clz r5,r4
    ubfx r6,r2,#13,#15
2:
    mov r11,r4
3:
    lsl r12,r11,r5
    orr r12,r12,r6,lsl r3
    orr r12,r12,r1
    mcr p15,0,r12,c7,c14,2
    subs r11,r11,#1
    bge 3b
    subs r6,r6,#1
    bge 2b
    dsb sy
5:
    add r7,r7,#1
    cmp r7,#7
    blt 1b
    mov r0,#0
    mcr p15,2,r0,c0,c0,0
    dsb sy
    isb
    mrc p15,0,r1,c1,c0,0
    bic r1,r1,#1 // MMU
    bic r1,r1,#4 // D cache
    bic r1,r1,#0x1000 // I cache
    bic r1,r1,#0x800 // branch prediction
    bic r1,r1,#0x2000 // high vectors
    mcr p15,0,r1,c1,c0,0
    isb
    mcr p15,0,r0,c8,c7,0 // unified TLB
    mcr p15,0,r0,c7,c5,0 // I cache
    mcr p15,0,r0,c7,c5,6 // branch predictor
    mcr p15,0,r0,c12,c0,0 // VBAR
    dsb sy
    isb
    mov r1,r10
6:
    ldr r2,[r8],#4
    str r2,[r1],#4
    subs r9,r9,#4
    bne 6b
    dsb sy
    mcr p15,0,r0,c7,c5,0
    dsb sy
    isb
    mov r0,#0
    mov r1,#0
    mov r2,#0 // profile does not use DTB/ATAGS or firmware entry registers
    mov lr,#0
    bx r10
chain_stub_end:
.section .note.GNU-stack,"",%progbits
