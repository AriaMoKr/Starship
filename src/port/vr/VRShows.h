#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// @ar: How the headset shows the pictures of the game's step that is being drawn: the game is all around the player (VR), or
// it's in their own room (AR), behind a window or as a miniature. (In the order of Fast::VRShow)
enum { VR_SHOWS_AROUND, VR_SHOWS_WINDOW, VR_SHOWS_MINIATURE };
int32_t VR_Showing(void);
// @ar: the miniature: how much of it the game's fades leave (0 to 1): there is no picture around it to fill with black
void VR_SetMiniatureShare(float share);
// @ar: the miniature: where the player's eyes are, from its origin (the ground under the ship, in the middle of the way)
void VR_MiniatureViewer(float* x, float* y, float* z);
// @ar: and where the tablet's camera is that shows it live. False: no tablet does
bool VR_MiniatureCamera(float* x, float* y, float* z);

#ifdef __cplusplus
}
#endif
