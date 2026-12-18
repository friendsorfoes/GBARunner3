#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/// @brief Shows an error message on the screen and halts. Lines are separated
///        by \n and can be up to 42 characters long. Lower case letters are
///        shown as upper case. This can only be used during startup, after vram
///        block D has been mapped to lcdc.
/// @param message The message to show.
[[gnu::noreturn]] void err_showFatalError(const char* message);

#ifdef __cplusplus
}
#endif
