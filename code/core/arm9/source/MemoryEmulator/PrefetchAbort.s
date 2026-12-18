.section ".itcm", "ax"
.arm

#include "AsmMacros.inc"
#include "VirtualMachine/VMDtcmDefs.inc"
#include "MemoryEmulator/RomDefs.h"

arm_func memu_prefetchAbort
    sub lr, lr, #4
    cmp lr, #0x07000000
        bhs absoluteRom
    cmp lr, #0x03000000
        addhss pc, lr, #0x003F0000 // obj vram
    // relative rom (DS address outside of the executable part of main memory)
    ldr sp,= gRomLinear
    ldr sp, [sp, #ROM_LINEAR_OFFS_DS_TO_GBA]
    add lr, lr, sp

absoluteRom:
    ldr sp,= gRomLinear
    ldr sp, [sp, #ROM_LINEAR_OFFS_GBA_BASE]
    sub lr, lr, sp
    ldr sp,= gRomLinear
    ldr sp, [sp, #ROM_LINEAR_OFFS_SIZE]
    cmp lr, sp
        addlos pc, lr, #ROM_LINEAR_DS_ADDRESS // inside the linear rom window
    ldr sp,= gRomLinear
    ldr sp, [sp, #ROM_LINEAR_OFFS_GBA_BASE]
    add lr, lr, sp

1:
#ifdef GBAR3_HICODE_CACHE_MAPPING
    ldr sp,= dtcmStackEnd
    push {r0-r3, r12, lr}
    mov r0, lr
    bl hic_mapRomBlock
    ldmfd sp, {r0-r3, r12, pc}^
#else
    // Code outside of the linear rom window is executed.
    // Move the window such that it contains the code.
    ldr sp,= dtcmStackEnd
    push {r0-r3, r12, lr}
    mov r0, lr
    mrs r1, spsr
    bl rlin_handleCodeOutsideWindow
    str r0, [sp, #20] // new return address
    ldmfd sp, {r0-r3, r12, pc}^
#endif

.pool

.end
