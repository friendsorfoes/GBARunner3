.altmacro
#include "AsmMacros.inc"

.section ".dtcm", "aw"

// Used for reload value 0 with prescaler 1024, which cannot be represented exactly by the ds timers.
.global emu_lastReadTimerValues
emu_lastReadTimerValues:
    .word 0
    .word 0
    .word 0
    .word 0

// Per timer the number of bits that the difference between the ds timer counter
// and the ds reload value must be shifted left to get the number of elapsed gba ticks.
// 0 means that the default mapping of ds counter = gba counter * 2 is used.
.global emu_timerReadShift
emu_timerReadShift:
    .word 0
    .word 0
    .word 0
    .word 0

// Per timer the reload value of the ds timer
.global emu_timerDsReload
emu_timerDsReload:
    .word 0
    .word 0
    .word 0
    .word 0

.section ".itcm", "ax"

arm_func emu_timerCntLLoad16
    ldr r9, [r8]
    ldr r11,= (emu_ioRegisters - 0x04000000)
    tst r9, #(1 << 18) // cascade
    mov r9, r9, lsl #16
    mov r9, r9, lsr #16
    bxne lr
    ldr r10,= (emu_timerReadShift - 0x04000100)
    ldr r10, [r10, r8]
    cmp r10, #0
        bne emu_timerCntLLoad16Scaled
    ldr r10, [r8, r11]
    mov r9, r9, lsr #1
    movs r10, r10, lsl #16
    beq emu_timerCntLLoad16_reload0
    orrmi r9, r9, #0x8000
    bx lr

emu_timerCntLLoad16_reload0:
    ldr r11,= (emu_lastReadTimerValues - 0x04000100)
    ldrh r12, [r11, r8]
    tst r12, #0x8000
    orrne r9, r9, #0x8000
    cmp r9, r12
    eorlo r9, r9, #0x8000
    strh r9, [r11, r8]
    bx lr

emu_timerCntLLoad16Scaled:
    // gba counter = gba reload + ((ds counter - ds reload) << shift)
    ldr r12,= (emu_timerDsReload - 0x04000100)
    ldr r12, [r12, r8]
    sub r9, r9, r12
    ldrh r12, [r11, r8]
    add r9, r12, r9, lsl r10
    mov r9, r9, lsl #16
    mov r9, r9, lsr #16
    bx lr

arm_func emu_timerCntLoad32
    push {lr}
    bl emu_timerCntLLoad16
    ldr r11,= (emu_ioRegisters - 0x04000000 + 2)
    ldrh r10, [r11, r8]
    orr r9, r9, r10, lsl #16
    pop {pc}

// Timer register writes are not very frequent, so they are handled in C (TimerStore.c).
arm_func emu_timerCntLStore16
    ldr pc,= emu_timerCntLStore16Slow

arm_func emu_timer0CntHStore16
arm_func emu_timerCntHStore16
    ldr pc,= emu_timerCntHStore16Slow

arm_func emu_timer0CntStore32
arm_func emu_timerCntStore32
    ldr pc,= emu_timerCntStore32Slow

.pool

.text

.macro timerStoreTrampoline name, func
arm_func \name
    push {r0-r3,r12,lr}
    mov r0, r8
    mov r1, r9
    bl \func
    pop {r0-r3,r12,lr}
    bx lr
.endm

timerStoreTrampoline emu_timerCntLStore16Slow, emu_timerStoreReload16
timerStoreTrampoline emu_timerCntHStore16Slow, emu_timerStoreControl16
timerStoreTrampoline emu_timerCntStore32Slow, emu_timerStore32

.end
