#include "common.h"
#include <string.h>
#include "Fat/ff.h"
#include "Fat/diskio.h"
#include "Fat/FsIpc.h"
#include "VirtualMachine/VMNestedIrq.h"
#include "cp15.h"
#include "Cpsr.h"
#include "Gui/FatalError.h"
#include "SdCache.h"

/// @brief Size of the cluster link map of the rom file. This is enough for
///        a file of 2047 fragments.
#define ROM_CLUSTER_TABLE_LENGTH    4096

typedef struct
{
    vu16 cacheBlock;
    vu32 romBlock;
} SdcFetch;

static SdcFetch sCurrentFetch;

[[gnu::section(".vramhi.bss")]]
void* sdc_romBlockToCacheBlock[SDC_ROM_BLOCK_COUNT];

/// @brief Random generator state for random cache replacement.
static u32 sRandomState;

/// @brief Maps sd cache blocks to rom blocks.
[[gnu::section(".ewram.bss")]] static u16 sCacheBlockToRomBlock[SDC_BLOCK_COUNT];

/// @brief The number of usable blocks in the cache. This can be less than the
///        total number of cache blocks when some blocks are permanently loaded.
static u32 sBlockCount;

static u32 sTabuLevel;
static u32 sTabuBlocks[2];
vu32 gSdCacheIrqForbiddenRomBlockReplacementRange;

[[gnu::section(".ewram.bss")]]
static DWORD sClusterTable[ROM_CLUSTER_TABLE_LENGTH];

// temporarily
extern FIL gFile;

/// @brief Returns a cache block to replace.
/// @return The index of the cache block to replace.
static u32 getBlockToReplace(void)
{
    sRandomState = sRandomState * 1566083941u + 2531011u;
    u32 maxPlusOne = sBlockCount;
    if (sTabuBlocks[0] != SDC_BLOCK_INVALID)
    {
        maxPlusOne--;
    }
    if (sTabuLevel > 0 && sTabuBlocks[1] != SDC_BLOCK_INVALID)
    {
        maxPlusOne--;
    }
    u32 block = ((sRandomState >> 16) * maxPlusOne) >> 16;
    if (block == sTabuBlocks[0])
    {
        block = maxPlusOne;
    }
    else if (sTabuLevel > 0 && block == sTabuBlocks[1])
    {
        block = maxPlusOne + 1;
    }

    return block;
}

static bool isCurrentlyFetching(void)
{
    return sCurrentFetch.cacheBlock != SDC_BLOCK_INVALID;
}

static void finishFetch()
{
    sCacheBlockToRomBlock[sCurrentFetch.cacheBlock] = sCurrentFetch.romBlock;
    sdc_romBlockToCacheBlock[sCurrentFetch.romBlock] = &sdc_cache[sCurrentFetch.cacheBlock][0];
    sCurrentFetch.romBlock = SDC_ROM_BLOCK_INVALID;
    sCurrentFetch.cacheBlock = SDC_BLOCK_INVALID;
    dc_drainWriteBuffer();
}

static u32 getSdSectorOfRomBlock(u32 romBlock)
{
    u32 romOffset = romBlock * SDC_BLOCK_SIZE;
    if (romOffset >= f_size(&gFile))
    {
        return 0;
    }

    FATFS* fs = gFile.obj.fs;
    u32* tbl = gFile.cltbl + 1;
    u32 csect = (UINT)(romOffset / 512 & (fs->csize - 1));
    u32 cshift = __builtin_ctz(fs->csize) + 9;
    u32 cl = (DWORD)(romOffset >> cshift);
    while (true)
    {
        u32 ncl = *tbl++;
        if (cl < ncl)
        {
            break;
        }
        cl -= ncl;
        tbl++;
    }
    u32 cluster = cl + *tbl - 2;
    u32 sector = fs->database + fs->csize * cluster;
    sector += csect;
    return sector;
}

static void fillOutOfBoundsCacheBlock(u32 romBlock, u32 cacheBlock)
{
    u32 romSize = f_size(&gFile);
    u32 powerOf2RomSize = romSize < 0x100000 ? 0x100000 : (1 << (32 - __builtin_clz(romSize - 1)));
    if (romBlock * SDC_BLOCK_SIZE < powerOf2RomSize)
    {
        memset(&sdc_cache[cacheBlock][0], 0xFF, SDC_BLOCK_SIZE);
    }
    else
    {
        for (u32 i = 0; i < SDC_BLOCK_SIZE; i += 4)
        {
            u32 address = romBlock * SDC_BLOCK_SIZE + i;
            u32 oobValue = (address >> 1) & 0xFFFF;
            *(u32 *)&sdc_cache[cacheBlock][i] = oobValue | ((oobValue + 1) << 16);
        }
    }

    sCacheBlockToRomBlock[cacheBlock] = romBlock;
    sdc_romBlockToCacheBlock[romBlock] = &sdc_cache[cacheBlock][0];
    dc_drainWriteBuffer();
}

/// @brief Loads a rom block to the given buffer.
/// @param romBlock Rom block index to load.
/// @param dst The destination buffer.
static void* loadRomBlock(u32 romBlock, u32 cacheBlock)
{
    u32 sector = getSdSectorOfRomBlock(romBlock);

    u32 irqs = fs_waitForCompletionOfCurrentTransaction(true);
    if (isCurrentlyFetching())
    {
        finishFetch();
    }

    void* currentCacheBlock = sdc_romBlockToCacheBlock[romBlock];
    if (currentCacheBlock)
    {
        arm_restoreIrqs(irqs);
        return currentCacheBlock;
    }

    if (cacheBlock == SDC_BLOCK_INVALID)
    {
        cacheBlock = getBlockToReplace();
        if ((arm_getCpsr() & 0x1F) == 0x12)
        {
            u32 forbiddenReplacementRange = gSdCacheIrqForbiddenRomBlockReplacementRange;
            if (forbiddenReplacementRange != 0)
            {
                u32 forbiddenReplacementRangeStart = forbiddenReplacementRange & 0xFFFF;
                u32 forbiddenReplacementRangeEnd = forbiddenReplacementRange >> 16;
                while (true)
                {
                    u32 oldRomBlock = sCacheBlockToRomBlock[cacheBlock];
                    if (oldRomBlock == SDC_ROM_BLOCK_INVALID ||
                        !(forbiddenReplacementRangeStart <= oldRomBlock && oldRomBlock < forbiddenReplacementRangeEnd))
                    {
                        break;
                    }
                    cacheBlock = getBlockToReplace();
                }
            }
        }
    }
    u32 oldRomBlock = sCacheBlockToRomBlock[cacheBlock];
    if (oldRomBlock != SDC_ROM_BLOCK_INVALID)
    {
        sdc_romBlockToCacheBlock[oldRomBlock] = NULL;
        sCacheBlockToRomBlock[cacheBlock] = SDC_ROM_BLOCK_INVALID;
    }

    FsWaitToken waitToken;
    if (sector != 0)
    {
        fs_readCacheAlignedSectorsAsync(
            gFile.obj.fs->pdrv == DEV_FAT ? FS_DEVICE_DLDI : FS_DEVICE_DSI_SD,
            &sdc_cache[cacheBlock][0], sector,
            SDC_BLOCK_SIZE / 512, &waitToken);
        sCurrentFetch.romBlock = romBlock;
        sCurrentFetch.cacheBlock = cacheBlock;
    }

    bool decreaseTabuLevel = false;
    if ((arm_getCpsr() & 0x1F) != 0x12 && sTabuLevel < 2)
    {
        sTabuBlocks[sTabuLevel++] = cacheBlock;
        decreaseTabuLevel = true;
    }

    arm_restoreIrqs(irqs);
    if (sector != 0)
    {
        irqs = fs_waitForCompletion(&waitToken, true);
        if (sCurrentFetch.romBlock == romBlock)
        {
            finishFetch();
        }
        arm_restoreIrqs(irqs);
    }
    else
    {
        fillOutOfBoundsCacheBlock(romBlock, cacheBlock);
    }

    if (decreaseTabuLevel)
    {
        sTabuLevel--;
    }

    return &sdc_cache[cacheBlock][0];
}

extern void logAddress(u32 address);

const void* sdc_loadRomBlockDirect(u32 romAddress)
{
    vm_enableNestedIrqs();
    // logAddress(romAddress);
    u32 romBlock = ((romAddress << 7) >> 7) / SDC_BLOCK_SIZE;
    void* cacheBlock = loadRomBlock(romBlock, SDC_BLOCK_INVALID);
    vm_disableNestedIrqs();
    return cacheBlock;
}

static inline bool isRegularCacheBlock(const void* data)
{
    return (u32)data >= (u32)&sdc_cache[0][0] && (u32)data < (u32)&sdc_cache[0][0] + sBlockCount * SDC_BLOCK_SIZE;
}

static inline bool isPermanentCacheBlock(const void* data)
{
    return (u32)data >= (u32)&sdc_cache[0][0] + sBlockCount * SDC_BLOCK_SIZE && (u32)data < (u32)&sdc_cache[0][0] + SDC_BLOCK_COUNT * SDC_BLOCK_SIZE;
}

void* sdc_loadRomBlockForPatching(u32 romAddress)
{
    u32 romBlock = ((romAddress << 7) >> 7) / SDC_BLOCK_SIZE;
    void* data = sdc_romBlockToCacheBlock[romBlock];
    // if not loaded at all yet, or not permanent
    if (!isPermanentCacheBlock(data))
    {
        if (data)
        {
            // if already loaded, but not permanent, invalidate block
            sdc_romBlockToCacheBlock[romBlock] = NULL;
            if (isRegularCacheBlock(data))
            {
                sCacheBlockToRomBlock[((u32)data - (u32)&sdc_cache[0][0]) / SDC_BLOCK_SIZE] = SDC_ROM_BLOCK_INVALID;
            }
        }

        // make sure the block to be used is not in use anymore
        u32 newBlock = --sBlockCount;
        u32 oldRomBlock = sCacheBlockToRomBlock[newBlock];
        if (oldRomBlock != SDC_ROM_BLOCK_INVALID)
        {
            sdc_romBlockToCacheBlock[oldRomBlock] = NULL;
            sCacheBlockToRomBlock[newBlock] = SDC_ROM_BLOCK_INVALID;
        }

        data = loadRomBlock(romBlock, newBlock);
    }
    return (void*)((u32)data + (romAddress & SDC_BLOCK_MASK));
}

void sdc_setLinearMapping(u32 romBlock, u32 blockCount, u8* dsAddress)
{
    u32 irqs = arm_disableIrqs();
    for (u32 i = 0; i < blockCount; i++)
    {
        void* data = sdc_romBlockToCacheBlock[romBlock + i];
        if (isPermanentCacheBlock(data))
        {
            // keep patched blocks
            continue;
        }
        if (isRegularCacheBlock(data))
        {
            sCacheBlockToRomBlock[((u32)data - (u32)&sdc_cache[0][0]) / SDC_BLOCK_SIZE] = SDC_ROM_BLOCK_INVALID;
        }
        sdc_romBlockToCacheBlock[romBlock + i] = dsAddress + i * SDC_BLOCK_SIZE;
    }
    arm_restoreIrqs(irqs);
}

void sdc_clearLinearMapping(u32 romBlock, u32 blockCount, const u8* dsAddress)
{
    u32 irqs = arm_disableIrqs();
    for (u32 i = 0; i < blockCount; i++)
    {
        if (sdc_romBlockToCacheBlock[romBlock + i] == dsAddress + i * SDC_BLOCK_SIZE)
        {
            sdc_romBlockToCacheBlock[romBlock + i] = NULL;
        }
    }
    arm_restoreIrqs(irqs);
}

u32 sdc_getRomFileSize(void)
{
    return f_size(&gFile);
}

void sdc_readRomBlocksDirect(u32 romBlock, u32 blockCount, void* dst)
{
    // make sure no fetch is in progress
    u32 irqs = fs_waitForCompletionOfCurrentTransaction(true);
    if (isCurrentlyFetching())
    {
        finishFetch();
    }
    arm_restoreIrqs(irqs);

    FsDevice device = gFile.obj.fs->pdrv == DEV_FAT ? FS_DEVICE_DLDI : FS_DEVICE_DSI_SD;
    u8* dstPtr = (u8*)dst;
    u32 runStartSector = 0;
    u32 runSectorCount = 0;
    u8* runDst = NULL;
    for (u32 i = 0; i < blockCount; i++)
    {
        u32 sector = getSdSectorOfRomBlock(romBlock + i);
        if (sector == 0)
        {
            // beyond the end of the file
            if (runSectorCount != 0)
            {
                fs_readSectors(device, runDst, runStartSector, runSectorCount);
                runSectorCount = 0;
            }
            memset(dstPtr, 0xFF, SDC_BLOCK_SIZE);
        }
        else if (runSectorCount != 0 && sector == runStartSector + runSectorCount && runSectorCount < 256)
        {
            runSectorCount += SDC_BLOCK_SIZE / 512;
        }
        else
        {
            if (runSectorCount != 0)
            {
                fs_readSectors(device, runDst, runStartSector, runSectorCount);
            }
            runStartSector = sector;
            runSectorCount = SDC_BLOCK_SIZE / 512;
            runDst = dstPtr;
        }
        dstPtr += SDC_BLOCK_SIZE;
    }
    if (runSectorCount != 0)
    {
        fs_readSectors(device, runDst, runStartSector, runSectorCount);
    }
}

[[gnu::section(".ewram.bss"), gnu::aligned(32)]]
static u8 sSectorTempBuffer[512];

void sdc_readRomBytesDirect(u32 romOffset, u32 length, void* dst)
{
    // make sure no fetch is in progress
    u32 irqs = fs_waitForCompletionOfCurrentTransaction(true);
    if (isCurrentlyFetching())
    {
        finishFetch();
    }
    arm_restoreIrqs(irqs);

    FsDevice device = gFile.obj.fs->pdrv == DEV_FAT ? FS_DEVICE_DLDI : FS_DEVICE_DSI_SD;
    u8* dstPtr = (u8*)dst;
    while (length > 0)
    {
        u32 sectorOffset = romOffset & 511;
        u32 sector = getSdSectorOfRomBlock(romOffset >> SDC_BLOCK_SHIFT);
        if (sector != 0)
        {
            sector += (romOffset & SDC_BLOCK_MASK) >> 9;
        }
        if (sector == 0)
        {
            // beyond the end of the file
            u32 chunk = 512 - sectorOffset;
            if (chunk > length)
                chunk = length;
            memset(dstPtr, 0xFF, chunk);
            dstPtr += chunk;
            romOffset += chunk;
            length -= chunk;
        }
        else if (sectorOffset == 0 && length >= 512)
        {
            // read as many whole sectors as possible within this block at once
            u32 count = length >> 9;
            u32 sectorsLeftInBlock = (SDC_BLOCK_SIZE - (romOffset & SDC_BLOCK_MASK)) >> 9;
            if (count > sectorsLeftInBlock)
                count = sectorsLeftInBlock;
            fs_readSectors(device, dstPtr, sector, count);
            dstPtr += count << 9;
            romOffset += count << 9;
            length -= count << 9;
        }
        else
        {
            u32 chunk = 512 - sectorOffset;
            if (chunk > length)
                chunk = length;
            fs_readSectors(device, sSectorTempBuffer, sector, 1);
            memcpy(dstPtr, sSectorTempBuffer + sectorOffset, chunk);
            dstPtr += chunk;
            romOffset += chunk;
            length -= chunk;
        }
    }
}

void sdc_init(void)
{
    sRandomState = 0xA512ED48; // initial random seed
    sBlockCount = SDC_BLOCK_COUNT;
    for (u32 i = 0; i < SDC_ROM_BLOCK_COUNT; i++)
    {
        sdc_romBlockToCacheBlock[i] = NULL;
    }
    for (u32 i = 0; i < SDC_BLOCK_COUNT; i++)
    {
        sCacheBlockToRomBlock[i] = SDC_ROM_BLOCK_INVALID;
    }

    sCurrentFetch.cacheBlock = SDC_BLOCK_INVALID;
    sCurrentFetch.romBlock = SDC_ROM_BLOCK_INVALID;
    gSdCacheIrqForbiddenRomBlockReplacementRange = 0;
    sTabuLevel = 0;
    sTabuBlocks[0] = SDC_BLOCK_INVALID;
    sTabuBlocks[1] = SDC_BLOCK_INVALID;
    gIrqYieldingEnabled = true;

    sClusterTable[0] = ROM_CLUSTER_TABLE_LENGTH;
    gFile.cltbl = sClusterTable;
    FRESULT result = f_lseek(&gFile, CREATE_LINKMAP);
    // rom data is read directly by sector, which needs a complete table
    if (result == FR_NOT_ENOUGH_CORE)
    {
        err_showFatalError("The ROM file is too fragmented.\nDelete it and copy it to the card again.");
    }
    else if (result != FR_OK)
    {
        err_showFatalError("Could not read the ROM file.");
    }
}
