#include "common.h"
#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include "MemFastSearch.h"
#include "cp15.h"
#include "SdCache/SdCache.h"
#include "JitPatcher/JitCommon.h"
#include "RomLinear.h"

#define ROM_LINEAR_MAX_PATCHES      256

typedef struct
{
    u32 gbaAddress;
    u32 value;
    u32 size;
} rlin_patch_t;

DTCM_DATA rom_linear_t gRomLinear;

[[gnu::section(".ewram.bss")]]
static rlin_patch_t sPatches[ROM_LINEAR_MAX_PATCHES];
static u32 sPatchCount;

/// @brief Size of the rom rounded up to a multiple of the sd cache block size.
static u32 sRomSize;

/// @brief Number of rom blocks in the window that are mapped for data reads.
static u32 sMappedBlockCount;

static bool isDsiMode(void)
{
    return ((*(vu32*)0x04004000) & 3) == 1;
}

void rlin_init(u32 romFileSize)
{
    sPatchCount = 0;
    sMappedBlockCount = 0;
    sRomSize = (romFileSize + SDC_BLOCK_MASK) & ~SDC_BLOCK_MASK;
    if (sRomSize > 32 * 1024 * 1024)
        sRomSize = 32 * 1024 * 1024;

    if (isDsiMode())
    {
        gRomLinear.maxSize = ROM_LINEAR_TWL_MAX_SIZE;
        gRomLinear.jitBits = (u8*)ROM_LINEAR_TWL_JIT_BITS_ADDRESS;
        gRomLinear.jitAuxBits = (u16*)ROM_LINEAR_TWL_JIT_AUX_BITS_ADDRESS;
    }
    else
    {
        gRomLinear.maxSize = ROM_LINEAR_SIZE;
        gRomLinear.jitBits = (u8*)gJitState.staticRomJitBits;
        gRomLinear.jitAuxBits = (u16*)gJitState.staticRomJitAuxBits;
    }

    gRomLinear.size = gRomLinear.maxSize;
    gRomLinear.dsEnd = ROM_LINEAR_DS_ADDRESS + gRomLinear.size;
    gRomLinear.gbaBase = ROM_LINEAR_GBA_ADDRESS;
    gRomLinear.gbaEnd = ROM_LINEAR_GBA_ADDRESS + gRomLinear.size;
    gRomLinear.dsToGba = ROM_LINEAR_GBA_ADDRESS - ROM_LINEAR_DS_ADDRESS;
}

static u32 getMappableBlockCount(u32 gbaBase)
{
    u32 romOffset = gbaBase - 0x08000000;
    if (romOffset >= sRomSize)
        return 0;
    u32 count = (sRomSize - romOffset) >> SDC_BLOCK_SHIFT;
    u32 maxCount = gRomLinear.size >> SDC_BLOCK_SHIFT;
    return count < maxCount ? count : maxCount;
}

static void applyPatchToWindow(const rlin_patch_t* patch)
{
    if (!rlin_isGbaAddressInWindow(patch->gbaAddress))
        return;
    u32 dsAddress = rlin_gbaToDs(patch->gbaAddress);
    if (patch->size == 2)
        *(u16*)dsAddress = patch->value;
    else
        *(u32*)dsAddress = patch->value;
    rlin_markDsAddressModified(dsAddress);
}

void rlin_mapWindowForDataReads(void)
{
    sMappedBlockCount = getMappableBlockCount(gRomLinear.gbaBase);
    sdc_setLinearMapping((gRomLinear.gbaBase - 0x08000000) >> SDC_BLOCK_SHIFT,
        sMappedBlockCount, (u8*)ROM_LINEAR_DS_ADDRESS);
}

void rlin_patch16(u32 gbaAddress, u16 value)
{
    if (sPatchCount >= ROM_LINEAR_MAX_PATCHES)
        return;
    rlin_patch_t* patch = &sPatches[sPatchCount++];
    patch->gbaAddress = gbaAddress;
    patch->value = value;
    patch->size = 2;
    applyPatchToWindow(patch);
}

void rlin_patch32(u32 gbaAddress, u32 value)
{
    if (sPatchCount >= ROM_LINEAR_MAX_PATCHES)
        return;
    rlin_patch_t* patch = &sPatches[sPatchCount++];
    patch->gbaAddress = gbaAddress;
    patch->value = value;
    patch->size = 4;
    applyPatchToWindow(patch);
}

void rlin_markDsAddressModifiedSlow(u32 dsAddress)
{
    u32 offset = dsAddress - ROM_LINEAR_DS_ADDRESS;
    u32 blockInWindow = offset >> SDC_BLOCK_SHIFT;
    if (blockInWindow >= sMappedBlockCount)
        return;
    u32 romBlock = ((gRomLinear.gbaBase - 0x08000000) >> SDC_BLOCK_SHIFT) + blockInWindow;
    const u8* dsBlock = (const u8*)(dsAddress & ~SDC_BLOCK_MASK);
    if (sdc_romBlockToCacheBlock[romBlock] == dsBlock)
    {
        // data reads must not see the changes, so let them go through the sd cache
        sdc_romBlockToCacheBlock[romBlock] = NULL;
    }
}

/// @brief Moves the window to start at the given GBA address and loads it.
static void moveWindow(u32 newGbaBase)
{
    // remove the data read mappings of the old window
    sdc_clearLinearMapping((gRomLinear.gbaBase - 0x08000000) >> SDC_BLOCK_SHIFT,
        sMappedBlockCount, (const u8*)ROM_LINEAR_DS_ADDRESS);
    sMappedBlockCount = 0;

    gRomLinear.gbaBase = newGbaBase;
    gRomLinear.gbaEnd = newGbaBase + gRomLinear.size;
    gRomLinear.dsToGba = newGbaBase - ROM_LINEAR_DS_ADDRESS;

    sdc_readRomBlocksDirect((newGbaBase - 0x08000000) >> SDC_BLOCK_SHIFT,
        gRomLinear.size >> SDC_BLOCK_SHIFT, (void*)ROM_LINEAR_DS_ADDRESS);

    rlin_mapWindowForDataReads();

    jit_resetRomWindowBits();

    for (u32 i = 0; i < sPatchCount; i++)
    {
        applyPatchToWindow(&sPatches[i]);
    }

    dc_drainWriteBuffer();
    ic_invalidateAll();
}

/// @brief Determines the best window base for executing code at the given address.
static u32 chooseWindowBase(u32 gbaAddress)
{
    u32 romOffset = gbaAddress - 0x08000000;
    if (romOffset < gRomLinear.size)
        return 0x08000000;

    // Rom offsets are relative to 0x08000000 here.
    // Prefer to align the window with the start of a 1MB block, which is where
    // the games in multi game compilations usually start. However, when the window
    // would extend beyond the end of the rom, move it back to cover as much rom
    // as possible.
    u32 base = romOffset & ~0xFFFFF;
    if (sRomSize > gRomLinear.size && base + gRomLinear.size > sRomSize)
        base = sRomSize - gRomLinear.size;
    if (base > romOffset)
        base = romOffset & ~SDC_BLOCK_MASK;
    return 0x08000000 + base;
}

u32 rlin_handleCodeOutsideWindow(u32 gbaAddress, u32 spsr)
{
    // normalize rom mirrors (0x0A000000 and 0x0C000000)
    if (gbaAddress >= 0x08000000 && gbaAddress < 0x0E000000)
        gbaAddress = 0x08000000 | (gbaAddress & 0x01FFFFFF);

    if (gbaAddress < 0x08000000 || gbaAddress >= 0x0E000000 ||
        gbaAddress - 0x08000000 >= sRomSize)
    {
        // jump to an address without executable code
        while (true);
    }

    if (!rlin_isGbaAddressInWindow(gbaAddress))
    {
        moveWindow(chooseWindowBase(gbaAddress));
    }

    u32 dsAddress = rlin_gbaToDs(gbaAddress);
    jit_ensureBlockJitted((void*)(dsAddress | ((spsr & 0x20) ? 1 : 0)));
    return dsAddress;
}

#define SEARCH_CHUNK_SIZE   (16 * 1024)
#define SEARCH_PREFIX_SIZE  32

static u32 searchMemory(const u8* data, u32 length, u32 gbaAddressOfData, const u32* signature,
    u32* results, u32 resultCount, u32 maxResults)
{
    const u8* end = data + length;
    while (resultCount < maxResults && data + 16 <= end)
    {
        const u32* match = NULL;
        if (end - data >= 64)
        {
            match = mem_fastSearch16((const u32*)data, end - data, signature);
            if (match && (const u8*)match + 16 > end)
                match = NULL;
        }
        if (!match)
        {
            // check the tail, which mem_fastSearch16 may not handle
            const u8* tail = end - data >= 64 ? end - 64 : data;
            for (const u32* p = (const u32*)tail; (const u8*)(p + 4) <= end; p++)
            {
                if (p[0] == signature[0] && p[1] == signature[1] &&
                    p[2] == signature[2] && p[3] == signature[3])
                {
                    match = p;
                    break;
                }
            }
            if (!match)
                break;
        }
        results[resultCount++] = gbaAddressOfData + ((const u8*)match - data);
        gbaAddressOfData += ((const u8*)match - data) + 4;
        data = (const u8*)match + 4;
    }
    return resultCount;
}

static u32 searchRomRange(u32 romStart, u32 romEnd, u8* buffer, const u32* signature,
    u32* results, u32 resultCount, u32 maxResults)
{
    bool hasPrefix = false;
    for (u32 offset = romStart; offset < romEnd && resultCount < maxResults; offset += SEARCH_CHUNK_SIZE)
    {
        u32 chunkSize = romEnd - offset;
        if (chunkSize > SEARCH_CHUNK_SIZE)
            chunkSize = SEARCH_CHUNK_SIZE;
        if (hasPrefix)
        {
            // keep the last bytes of the previous chunk to find matches on the boundary
            memcpy(buffer, buffer + SEARCH_CHUNK_SIZE, SEARCH_PREFIX_SIZE);
        }
        sdc_readRomBlocksDirect(offset >> SDC_BLOCK_SHIFT,
            (chunkSize + SDC_BLOCK_MASK) >> SDC_BLOCK_SHIFT, buffer + SEARCH_PREFIX_SIZE);
        if (hasPrefix)
        {
            resultCount = searchMemory(buffer + SEARCH_PREFIX_SIZE - 12, chunkSize + 12,
                0x08000000 + offset - 12, signature, results, resultCount, maxResults);
        }
        else
        {
            resultCount = searchMemory(buffer + SEARCH_PREFIX_SIZE, chunkSize,
                0x08000000 + offset, signature, results, resultCount, maxResults);
        }
        hasPrefix = chunkSize == SEARCH_CHUNK_SIZE;
    }
    return resultCount;
}

u32 rlin_findAllOccurrences(const u32* signature, u32* results, u32 maxResults)
{
    u32 resultCount = 0;

    // search the window, which is already in memory
    u32 windowRomOffset = gRomLinear.gbaBase - 0x08000000;
    u32 windowLength = 0;
    if (windowRomOffset < sRomSize)
    {
        windowLength = sRomSize - windowRomOffset;
        if (windowLength > gRomLinear.size)
            windowLength = gRomLinear.size;
        resultCount = searchMemory((const u8*)ROM_LINEAR_DS_ADDRESS, windowLength,
            gRomLinear.gbaBase, signature, results, resultCount, maxResults);
    }

    // search the rest of the rom on the sd card
    bool searchBefore = windowRomOffset > 0;
    bool searchAfter = windowRomOffset + windowLength < sRomSize;
    if (searchBefore || searchAfter)
    {
        u8* buffer = (u8*)memalign(32, SEARCH_PREFIX_SIZE + SEARCH_CHUNK_SIZE + 64);
        if (buffer)
        {
            if (searchBefore)
            {
                u32 end = windowRomOffset < sRomSize ? windowRomOffset : sRomSize;
                resultCount = searchRomRange(0, end, buffer, signature, results, resultCount, maxResults);
            }
            if (searchAfter)
            {
                resultCount = searchRomRange(windowRomOffset + windowLength, sRomSize,
                    buffer, signature, results, resultCount, maxResults);
            }
            free(buffer);
        }
    }

    return resultCount;
}

u32 rlin_patchAllOccurrences16(const u32* signature, u16 value)
{
    u32 results[16];
    u32 count = rlin_findAllOccurrences(signature, results, 16);
    for (u32 i = 0; i < count; i++)
    {
        rlin_patch16(results[i], value);
    }
    return count;
}
