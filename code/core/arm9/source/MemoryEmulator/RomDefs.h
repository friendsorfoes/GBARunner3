#pragma once

// The linear rom window is a contiguous part of the GBA rom that is loaded
// into main memory at ROM_LINEAR_DS_ADDRESS. Code inside this window runs natively.
// The size of the window (and the GBA address it starts at) is decided at runtime:
// - DS mode (4MB main memory): 2MB starting at 0x08000000, as before.
// - DSi mode (16MB main memory): up to ROM_LINEAR_TWL_MAX_SIZE bytes.
// The current window is described by gRomLinear (see RomLinear.h).

/// @brief Default GBA address of the start of the window.
#define ROM_LINEAR_GBA_ADDRESS          0x08000000
/// @brief DS address of the start of the window. This is fixed.
#define ROM_LINEAR_DS_ADDRESS           0x02200000
/// @brief Window size in DS mode.
#define ROM_LINEAR_SIZE                 0x00200000

/// @brief Maximum window size in DSi mode.
#define ROM_LINEAR_TWL_MAX_SIZE         0x00B80000
/// @brief Location of the JIT bits for the window in DSi mode (1 bit per halfword).
#define ROM_LINEAR_TWL_JIT_BITS_ADDRESS     (ROM_LINEAR_DS_ADDRESS + ROM_LINEAR_TWL_MAX_SIZE)
#define ROM_LINEAR_TWL_JIT_BITS_SIZE        (ROM_LINEAR_TWL_MAX_SIZE / 16)
/// @brief Location of the JIT auxiliary bits for the window in DSi mode (2 bits per halfword).
#define ROM_LINEAR_TWL_JIT_AUX_BITS_ADDRESS (ROM_LINEAR_TWL_JIT_BITS_ADDRESS + ROM_LINEAR_TWL_JIT_BITS_SIZE)
#define ROM_LINEAR_TWL_JIT_AUX_BITS_SIZE    (ROM_LINEAR_TWL_MAX_SIZE / 8)
#define ROM_LINEAR_TWL_END_ADDRESS          (ROM_LINEAR_TWL_JIT_AUX_BITS_ADDRESS + ROM_LINEAR_TWL_JIT_AUX_BITS_SIZE)

// Field offsets of rom_linear_t for use in assembly
#define ROM_LINEAR_OFFS_SIZE            0
#define ROM_LINEAR_OFFS_DS_END          4
#define ROM_LINEAR_OFFS_GBA_BASE        8
#define ROM_LINEAR_OFFS_GBA_END         12
#define ROM_LINEAR_OFFS_DS_TO_GBA       16
#define ROM_LINEAR_OFFS_JIT_BITS        20
#define ROM_LINEAR_OFFS_JIT_AUX_BITS    24
