#pragma once

/// @brief Small fixes to the code of specific games, for places where the code
///        only works with the timing or the cpu of the GBA.
class GameCodePatches
{
public:
    /// @brief Applies the patches for the given game.
    /// @return True if a patch was applied, or false otherwise.
    bool TryApplyPatches(u32 gameCode);
};
