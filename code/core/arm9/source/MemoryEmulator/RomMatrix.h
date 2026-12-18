#pragma once

// Emulation of the 3DMATRIX memory mapper that is used by the 64MB GBA Video carts.
// Writes to 0x08800100-0x088001FF can map 512 byte pages of the entire rom
// into the first 8KB of the gba address space.

#ifdef __cplusplus
extern "C" {
#endif

extern u32 gRomMatrixEnabled;

/// @brief Enables the mapper when the rom requires it. Must be called after the rom is loaded.
/// @param romFileSize The size of the rom file.
/// @param gameCode The game code from the rom header.
void mtx_init(u32 romFileSize, u32 gameCode);

/// @brief Handles a write to the rom area.
/// @param address The gba address that is written.
/// @param value The value that is written.
/// @param size The size of the write in bytes.
void mtx_write(u32 address, u32 value, u32 size);

#ifdef __cplusplus
}
#endif
