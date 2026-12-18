.section ".itcm", "ax"
.altmacro

#include "AsmMacros.inc"
#include "VirtualMachine/VMDtcmDefs.inc"
#include "MemoryEmulator/RomDefs.h"

arm_func jit_thumbEnsureJittedHiReg
    ldr r8, [sp, #-4]

arm_func jit_thumbEnsureJitted
    ldr r12,= gRomLinear
    ldr r9, [r12, #ROM_LINEAR_OFFS_SIZE]
    cmp r8, #0x08000000
    blo 3f
    // GBA rom address; convert to DS address if inside the linear rom window
    ldr lr, [r12, #ROM_LINEAR_OFFS_GBA_BASE]
    sub lr, r8, lr
    cmp lr, r9
    bhs 1f
    add r8, lr, #ROM_LINEAR_DS_ADDRESS
    b 5f
3:
    sub lr, r8, #ROM_LINEAR_DS_ADDRESS
    cmp lr, r9
    bhs 1f
5:
    ldr r12, [r12, #ROM_LINEAR_OFFS_JIT_BITS]
    movs lr, lr, lsr #1
        biccc r10, r10, #0x20 // thumb bit
    ldrb r12, [r12, lr, lsr #3]
    and lr, lr, #0x7
    rsb lr, lr, #32
    movs r12, r12, lsl lr
    msrcs spsr, r10
    movcss pc, r8

1:
    tst r8, #1
        biceq r10, r10, #0x20 // thumb bit

    and lr, r8, #0x0FF00000
    cmp lr, #0x06800000
        beq 2f

    mov lr, r11, lsr #24
    cmp lr, #2
        moveq lr, #0
        mcreq p15, 0, lr, c7, c10, 4
        mcreq p15, 0, lr, c7, c5, 0

    push {r0-r3}
    mov r0, r8
    bl jit_ensureBlockJitted
    pop {r0-r3}
2:
    msr spsr, r10
    movs pc, r8

.pool
