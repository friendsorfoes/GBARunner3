#pragma once
#include "RomDefs.h"

/// @brief Describes the part of the rom that is linearly loaded in main memory.
typedef struct
{
    /// @brief Size of the window in bytes.
    u32 size;
    /// @brief Exclusive DS end address of the window (ROM_LINEAR_DS_ADDRESS + size).
    u32 dsEnd;
    /// @brief GBA address of the start of the window.
    u32 gbaBase;
    /// @brief Exclusive GBA end address of the window.
    u32 gbaEnd;
    /// @brief Value to add to a DS address in the window to get the GBA address.
    u32 dsToGba;
    /// @brief JIT bits for the window (1 bit per halfword).
    u8* jitBits;
    /// @brief JIT auxiliary bits for the window (2 bits per halfword).
    u16* jitAuxBits;
    /// @brief Maximum size the window can have.
    u32 maxSize;
} rom_linear_t;

#ifdef __cplusplus
#define RLIN_STATIC_ASSERT(x) static_assert(x, #x)
#else
#define RLIN_STATIC_ASSERT(x) _Static_assert(x, #x)
#endif

RLIN_STATIC_ASSERT(offsetof(rom_linear_t, size) == ROM_LINEAR_OFFS_SIZE);
RLIN_STATIC_ASSERT(offsetof(rom_linear_t, dsEnd) == ROM_LINEAR_OFFS_DS_END);
RLIN_STATIC_ASSERT(offsetof(rom_linear_t, gbaBase) == ROM_LINEAR_OFFS_GBA_BASE);
RLIN_STATIC_ASSERT(offsetof(rom_linear_t, gbaEnd) == ROM_LINEAR_OFFS_GBA_END);
RLIN_STATIC_ASSERT(offsetof(rom_linear_t, dsToGba) == ROM_LINEAR_OFFS_DS_TO_GBA);
RLIN_STATIC_ASSERT(offsetof(rom_linear_t, jitBits) == ROM_LINEAR_OFFS_JIT_BITS);
RLIN_STATIC_ASSERT(offsetof(rom_linear_t, jitAuxBits) == ROM_LINEAR_OFFS_JIT_AUX_BITS);

#ifdef __cplusplus
extern "C" {
#endif

extern rom_linear_t gRomLinear;

/// @brief Returns whether the given DS address is inside the linear rom window.
static inline bool rlin_isDsAddressInWindow(u32 dsAddress)
{
    return dsAddress - ROM_LINEAR_DS_ADDRESS < gRomLinear.size;
}

/// @brief Returns whether the given GBA rom address is inside the linear rom window.
static inline bool rlin_isGbaAddressInWindow(u32 gbaAddress)
{
    return gbaAddress - gRomLinear.gbaBase < gRomLinear.size;
}

/// @brief Converts a GBA rom address inside the window to a DS address.
static inline u32 rlin_gbaToDs(u32 gbaAddress)
{
    return gbaAddress - gRomLinear.dsToGba;
}

/// @brief Converts a DS address inside the window to a GBA rom address.
static inline u32 rlin_dsToGba(u32 dsAddress)
{
    return dsAddress + gRomLinear.dsToGba;
}

/// @brief Initializes the linear rom window for a rom of the given size.
///        The window starts at GBA address 0x08000000. The caller must load
///        the contents of the window and call rlin_mapWindowForDataReads.
void rlin_init(u32 romFileSize);

/// @brief Lets data reads of rom in the window use the linear copy instead of the sd cache.
void rlin_mapWindowForDataReads(void);

/// @brief Patches a halfword of code in the window. The patch is remembered and
///        reapplied when the window is moved. Data reads do not see the patch.
void rlin_patch16(u32 gbaAddress, u16 value);

/// @brief Patches a word of code in the window. The patch is remembered and
///        reapplied when the window is moved. Data reads do not see the patch.
void rlin_patch32(u32 gbaAddress, u32 value);

void rlin_markDsAddressModifiedSlow(u32 dsAddress);

/// @brief Finds all occurrences of the given 16 byte, 32-bit aligned signature in the entire rom.
/// @return The number of occurrences found. The GBA addresses are stored in results.
u32 rlin_findAllOccurrences(const u32* signature, u32* results, u32 maxResults);

/// @brief Finds all occurrences of the given signature in the entire rom and
///        patches the first halfword of each of them with rlin_patch16.
/// @return The number of occurrences that were patched.
u32 rlin_patchAllOccurrences16(const u32* signature, u16 value);

/// @brief Must be called when code in the window is modified (for example by the JIT),
///        such that data reads of the rom do not see the modification.
static inline void rlin_markDsAddressModified(u32 dsAddress)
{
    if (rlin_isDsAddressInWindow(dsAddress))
        rlin_markDsAddressModifiedSlow(dsAddress);
}

/// @brief Called from the prefetch abort handler when code outside of the window is executed.
/// @param gbaAddress The GBA address of the code.
/// @param spsr The spsr, used to determine arm or thumb mode.
/// @return The DS address to continue execution at.
u32 rlin_handleCodeOutsideWindow(u32 gbaAddress, u32 spsr);

#ifdef __cplusplus
}
#endif
