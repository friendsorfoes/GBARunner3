#pragma once
#include "SdCacheDefs.h"
#include "MemoryEmulator/HiCodeCacheMapping.h"
#include "cp15.h"

/// @brief The sd cache blocks.
extern u8 sdc_cache[SDC_BLOCK_COUNT][SDC_BLOCK_SIZE];

/// @brief Maps rom blocks to their location in memory.
///        A value of 0 indicates the block is not loaded.
///        This table includes pointers to the linearly loaded part of the rom.
extern void* sdc_romBlockToCacheBlock[SDC_ROM_BLOCK_COUNT];

extern vu32 gSdCacheIrqForbiddenRomBlockReplacementRange;

#ifdef __cplusplus
extern "C" {
#endif

/// @brief Loads a rom block into the cache. This method
///        assumes the block is not already in the cache.
/// @param romAddress An address in the rom to load to the cache.
/// @return A pointer to the newly loaded block.
const void* sdc_loadRomBlockDirect(u32 romAddress);

/// @brief Permanently loads the rom block that contains the given romAddress
///        into the sd cache for the purpose of applying patches.
/// @param romAddress An address in the block to load permanently into the cache.
/// @return A pointer to romAddress in the cache block.
void* sdc_loadRomBlockForPatching(u32 romAddress);

static inline const void* sdc_getRomBlock(u32 romAddress)
{
    u32 romBlock = ((romAddress << 7) >> 7) >> SDC_BLOCK_SHIFT;
    void* data = sdc_romBlockToCacheBlock[romBlock];
    if (data)
        return data;
// #ifdef GBAR3_HICODE_CACHE_MAPPING
//     hic_unmapRomBlock();
// #endif
//     ic_invalidateAll();
    return sdc_loadRomBlockDirect(romAddress);
}

static inline void sdc_resetIrqForbiddenReplacementRange(void)
{
    gSdCacheIrqForbiddenRomBlockReplacementRange = 0;
}

static inline void sdc_setIrqForbiddenReplacementRange(u32 romAddress, u32 length)
{
    if (romAddress < 0x08000000 || romAddress >= 0x0E000000)
    {
        sdc_resetIrqForbiddenReplacementRange();
        return;
    }
    romAddress = (romAddress << 7) >> 7;
    u32 startRomBlock = romAddress >> SDC_BLOCK_SHIFT;
    u32 endRomBlock = (romAddress + length + (SDC_BLOCK_SIZE - 1)) >> SDC_BLOCK_SHIFT;
    gSdCacheIrqForbiddenRomBlockReplacementRange = startRomBlock | (endRomBlock << 16);
}

/// @brief Initializes the sd cache.
void sdc_init(void);

/// @brief Maps the given rom blocks to a linearly loaded copy in main memory,
///        such that data reads are served from that copy. Blocks that were
///        permanently loaded for patching are not changed.
void sdc_setLinearMapping(u32 romBlock, u32 blockCount, u8* dsAddress);

/// @brief Removes mappings set by sdc_setLinearMapping.
void sdc_clearLinearMapping(u32 romBlock, u32 blockCount, const u8* dsAddress);

/// @brief Synchronously reads rom blocks from the sd card. This does not use the cache.
///        Blocks beyond the end of the rom file are filled with 0xFF.
/// @param romBlock The first rom block to read.
/// @param blockCount The number of blocks to read.
/// @param dst The destination. Must be 32-byte aligned and in main memory.
void sdc_readRomBlocksDirect(u32 romBlock, u32 blockCount, void* dst);

/// @brief Returns the size of the rom file in bytes.
u32 sdc_getRomFileSize(void);

/// @brief Reads bytes of the rom file directly from the sd card, bypassing the cache.
///        Unlike the other functions this also works beyond the first 32MB of the rom file.
/// @param romOffset The offset in the rom file to read from.
/// @param length The number of bytes to read.
/// @param dst The destination buffer.
void sdc_readRomBytesDirect(u32 romOffset, u32 length, void* dst);

#ifdef __cplusplus
}
#endif
