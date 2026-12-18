#include "common.h"
#include "SdCache/SdCache.h"
#include "MemFastSearch.h"
#include "MemoryEmulator/RomDefs.h"
#include "MemoryEmulator/RomLinear.h"
#include "BadMixerPatch.h"

static const u32 sBuggedMixerSignature[4] = { 0xE92D1FF0u, 0xE8B0000Fu, 0xE1A03203u, 0xE0822001u };

bool BadMixerPatch::TryApplyPatch()
{
    u32 results[4];
    u32 count = rlin_findAllOccurrences(sBuggedMixerSignature, results, 4);
    if (count == 0)
    {
        return false;
    }

    // some games contain it more than once
    for (u32 i = 0; i < count; i++)
    {
        // remove the writeback
        u32 address = results[i] + 4;
        rlin_patch32(address, 0xE890000F);
        *(u32*)sdc_loadRomBlockForPatching(address) = 0xE890000F;
    }

    return true;
}
