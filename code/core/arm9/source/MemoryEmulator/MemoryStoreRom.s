.text
.arm

#include "AsmMacros.inc"

// Stores to the rom area are rare, so these are not placed in itcm.

/// @param r8 The address to store to. This register is preserved.
/// @param r9 The value to store.
/// @param r10-r12 Trashed.
arm_func memu_store16RomSlow
    ldr r10,= gRomGpioEnabled
    ldr r10, [r10]
    cmp r10, #0
        bne romGpioStore16
    ldr r10,= gRomMatrixEnabled
    ldr r10, [r10]
    cmp r10, #0
        bxeq lr
    push {r0-r3,r12,lr}
    mov r0, r8
    mov r1, r9, lsl #16
    mov r1, r1, lsr #16
    mov r2, #2
    bl mtx_write
    pop {r0-r3,r12,lr}
    bx lr

arm_func memu_store32RomSlow
    ldr r10,= gRomGpioEnabled
    ldr r10, [r10]
    cmp r10, #0
        bne romGpioStore32
    ldr r10,= gRomMatrixEnabled
    ldr r10, [r10]
    cmp r10, #0
        bxeq lr
    push {r0-r3,r12,lr}
    mov r0, r8
    mov r1, r9
    mov r2, #4
    bl mtx_write
    pop {r0-r3,r12,lr}
    bx lr

// games with a clock never have the 3d matrix mapper
romGpioStore16:
    push {r0-r3,r12,lr}
    mov r0, r8
    mov r1, r9
    mov r2, #2
    bl rio_storeRom
    pop {r0-r3,r12,lr}
    bx lr

romGpioStore32:
    push {r0-r3,r12,lr}
    mov r0, r8
    mov r1, r9
    mov r2, #4
    bl rio_storeRom
    pop {r0-r3,r12,lr}
    bx lr

.pool
.end
