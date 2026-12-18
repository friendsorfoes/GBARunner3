#pragma once

/// @brief Patches for game code that reads a halfword from an odd address.
///        The GBA rotates such a read, but the arm9 ignores the lowest address bit.
class UnalignedReadPatches
{
public:
    /// @brief Applies the patches for the given game.
    /// @return True if a patch was applied, or false otherwise.
    bool TryApplyPatches(u32 gameCode);
};
