#include "common.h"
#include <string.h>
#include "SdCache/SdCache.h"
#include "RomDefs.h"
#include "RomLinear.h"
#include "RomMatrix.h"

#define MATRIX_WINDOW_SIZE  0x2000

u32 gRomMatrixEnabled;

static u32 sCmd;
static u32 sPaddr;
static u32 sVaddr;
static u32 sSize;

/// @brief The sd cache blocks that hold the first 8KB of the gba rom address space.
static u8* sWindowBlocks[MATRIX_WINDOW_SIZE / SDC_BLOCK_SIZE];

static void remap(void)
{
    // same validation as mGBA
    if (sVaddr & 0xFFFFE1FF)
        return;
    if (sSize & 0xFFFFE1FF)
        return;
    if ((sVaddr + sSize - 1) & 0xFFFFE000)
        return;

    u32 vaddr = sVaddr;
    u32 paddr = sPaddr;
    u32 remaining = sSize;
    while (remaining > 0)
    {
        u32 chunk = SDC_BLOCK_SIZE - (vaddr & SDC_BLOCK_MASK);
        if (chunk > remaining)
            chunk = remaining;
        sdc_readRomBytesDirect(paddr, chunk,
            sWindowBlocks[vaddr >> SDC_BLOCK_SHIFT] + (vaddr & SDC_BLOCK_MASK));
        vaddr += chunk;
        paddr += chunk;
        remaining -= chunk;
    }
}

void mtx_init(u32 romFileSize, u32 gameCode)
{
    gRomMatrixEnabled = false;
    if (romFileSize <= 32 * 1024 * 1024 || (gameCode & 0xFF) != 'M')
        return;

    // Use permanent cache blocks for the mapped area, such that data reads and dma
    // of the gba rom area see the mapped pages.
    for (u32 i = 0; i < MATRIX_WINDOW_SIZE / SDC_BLOCK_SIZE; i++)
    {
        sWindowBlocks[i] = (u8*)sdc_loadRomBlockForPatching(0x08000000 + i * SDC_BLOCK_SIZE);
    }

    sCmd = 0;
    sSize = 0x1000;
    sPaddr = 0;
    sVaddr = 0;
    remap();
    sPaddr = 0x200;
    sVaddr = 0x1000;
    remap();

    // Code in the mapped area is executed from the linear window. It has not been
    // executed or jitted yet, so it is safe to update it with the initial mapping.
    if (gRomLinear.gbaBase == 0x08000000)
    {
        for (u32 i = 0; i < MATRIX_WINDOW_SIZE / SDC_BLOCK_SIZE; i++)
        {
            memcpy((u8*)ROM_LINEAR_DS_ADDRESS + i * SDC_BLOCK_SIZE, sWindowBlocks[i], SDC_BLOCK_SIZE);
        }
    }

    gRomMatrixEnabled = true;
}

static void writeRegister(u32 reg, u32 value)
{
    switch (reg)
    {
        case 0x0:
        {
            sCmd = value;
            if (value == 0x01 || value == 0x11)
            {
                remap();
            }
            break;
        }
        case 0x4:
        {
            sPaddr = value & 0x03FFFFFF;
            break;
        }
        case 0x8:
        {
            sVaddr = value & 0x007FFFFF;
            break;
        }
        case 0xC:
        {
            if (value != 0)
            {
                sSize = value << 9;
            }
            break;
        }
    }
}

void mtx_write(u32 address, u32 value, u32 size)
{
    if (!gRomMatrixEnabled || (address & 0x01FFFF00) != 0x00800100)
        return;

    u32 reg = address & 0x3C;
    if (size == 4)
    {
        writeRegister(reg, value);
    }
    else if (size == 2)
    {
        // same behavior as mGBA: the halfword replaces the bottom half of the register
        value &= 0xFFFF;
        switch (reg)
        {
            case 0x0:
                writeRegister(reg, value | (sCmd & 0xFFFF0000));
                break;
            case 0x4:
                writeRegister(reg, value | (sPaddr & 0xFFFF0000));
                break;
            case 0x8:
                writeRegister(reg, value | (sVaddr & 0xFFFF0000));
                break;
            case 0xC:
                writeRegister(reg, value | (sSize & 0xFFFF0000));
                break;
        }
    }
}
