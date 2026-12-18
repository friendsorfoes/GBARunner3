.text
.altmacro

#include "AsmMacros.inc"
#include "VirtualMachine/VMUndefinedInstructions.inc"

// Boots a multiboot image that has been placed in ewram.
// The ewram is not cleared and SoftReset is told to jump to 0x02000000.
arm_func emu_resetVectorSkipBootAnimationMultiboot
    mov r5, #1
    mov r6, #0xFE // do not clear ewram
    b 2f

// based on the bootrom overlay used in open agb firm
arm_func emu_resetVectorSkipBootAnimation
    mov r5, #0
    mov r6, #0xFF
2:
    mov r0, #1
    mov r1, #0x4000000
    strb r0, [r1, #0x300] // POSTFLG

    // svc mode stack
    ldr r1,= 0x3007E1D
    mov r1, #0x93
    vmMSR cpsr, r1
    ldr sp,= 0x3007E88

    // system mode stack
    mov r1, #0x9F
    vmMSR cpsr, r1
    ldr sp,= 0x3007E78

    mov r4, #0x04000000
    mov r0, r6
    swi 0x010000 // RegisterRamReset
    ldr r0,= gGbaBios + 0xBC // SoftReset (0xB4) but skipping r2 & r4 loading.
    mov r2, r5 // 0 = jump to rom, otherwise jump to ewram
1:
    ldrb r1, [r4, #6] // REG_VCOUNT
    cmp r1, #126 // Loop until REG_VCOUNT == 126.
    bne 1b
    bx r0
