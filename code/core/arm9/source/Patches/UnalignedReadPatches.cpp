#include "common.h"
#include "GbaHeader.h"
#include "MemoryEmulator/RomLinear.h"
#include "UnalignedReadPatches.h"

#define THUMB_LDRH_R1_R1    0x8809
#define THUMB_LDRB_R1_R1    0x7809

bool UnalignedReadPatches::TryApplyPatches(u32 gameCode)
{
    if (gameCode != GAMECODE("BZ5E")) // Final Fantasy V Advance (USA)
        return false;

    // The monk's kick waits for a counter to reach a byte that is at an odd address.
    // With the halfword read of the game, this takes about 256 times as long on the arm9.
    const u32 address = 0x0807CAA8;
    if (*(const u16*)rlin_gbaToDs(address) != THUMB_LDRH_R1_R1)
        return false;

    rlin_patch16(address, THUMB_LDRB_R1_R1);
    return true;
}
