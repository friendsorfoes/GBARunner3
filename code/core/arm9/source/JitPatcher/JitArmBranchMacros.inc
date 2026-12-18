#pragma once

#include "MemoryEmulator/RomDefs.h"

/// @brief Checks if a branch from an instruction in the linear rom window goes to a
///        destination outside of the window. In that case the destination is converted
///        to a GBA address, which causes a prefetch abort that moves the window, and
///        the macro jumps to the given label, such that the branch stays patched.
///        Otherwise execution continues after the macro.
/// @param r8 Branch destination - 4.
/// @param r11 Instruction address + 4.
/// @param r9, r10, r12 Trashed.
.macro jitArmCheckBranchLeavingRomWindow leavingLabel
    ldr r9,= gRomLinear
    ldr r10, [r9, #ROM_LINEAR_OFFS_SIZE]
    sub r12, r11, #ROM_LINEAR_DS_ADDRESS
    sub r12, r12, #4
    cmp r12, r10
    bhs 1f // instruction not in the window
    add r12, r8, #4
    sub r12, r12, #ROM_LINEAR_DS_ADDRESS
    cmp r12, r10
        ldrhs r10, [r9, #ROM_LINEAR_OFFS_DS_TO_GBA]
        addhs r8, r8, r10
        bhs \leavingLabel
1:
.endm
