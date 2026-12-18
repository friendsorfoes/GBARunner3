#include "common.h"
#include "GbaHeader.h"
#include "MemoryEmulator/RomLinear.h"
#include "GameCodePatches.h"

struct GameCodePatch
{
    u32 gameCode;
    u32 address;
    u16 expected;
    u16 replacement;
};

static const GameCodePatch sPatches[] =
{
    // Final Fantasy V Advance (USA): the monk's kick waits for a counter to reach
    // a byte at an odd address. The halfword read of the game is rotated on the GBA,
    // but not on the arm9, so change ldrh r1, [r1] to ldrb r1, [r1].
    { GAMECODE("BZ5E"), 0x0807CAA8, 0x8809, 0x7809 },

    // Summon Night: Swordcraft Story 2 (USA): before a battle, the game waits for
    // 16 frames to pass, but never reads the frame counter again. Loading takes
    // longer than that on the GBA, but not on the DS, which hangs the game.
    // Branch back to the read of the counter: bls 0x080210B6.
    { GAMECODE("BSKE"), 0x080210BC, 0xD9FD, 0xD9FB },
};

bool GameCodePatches::TryApplyPatches(u32 gameCode)
{
    bool applied = false;
    for (const auto& patch : sPatches)
    {
        if (patch.gameCode != gameCode || *(const u16*)rlin_gbaToDs(patch.address) != patch.expected)
            continue;

        rlin_patch16(patch.address, patch.replacement);
        applied = true;
    }
    return applied;
}
