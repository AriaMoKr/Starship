#pragma once

// VR, the way Starship-VR draws it (SgtBilko76's Quest port, RionRage edition, tuned on the Steam Frame), on Windows:
// OpenXR on libultraship's Direct3D 11 renderer. Each eye runs the game's frame with the eye's own projection; 2D
// (HUD, menus, briefings) goes on a virtual screen in front of the player; stars, suns and backdrops sit at infinity.
// The co-op game's renderer does the drawing, so the post effects and lights are the same as on the monitor.

#include <cstdint>
#include <unordered_map>

#ifdef __cplusplus
#include <libultraship/libultraship.h>
namespace Fast {
class Interpreter;
}

namespace VR {
// Starts OpenXR on the renderer's Direct3D 11 device. False: no headset / runtime (the game stays on the monitor).
bool Init(void* d3dDevice, void* d3dContext);
void Shutdown();
bool IsActive();
// The headset's refresh rate (Hz)
uint32_t GetRefreshRate();
// @vrcoop: Auto resolution: the share (0.5-1) of the headset's resolution the game renders at (scaled up to the full size)
void SetAutoResolutionScale(float scale);
// One headset frame: both eyes run commands (with the given frame smoothing). Returns false if the headset showed
// nothing (not worn, paused).
bool RenderFrame(Fast::Interpreter* interpreter, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtxReplacements);
// Called once per game frame, after its headset frames
void EndGameFrame();
// The left eye's last picture (an ID3D11ShaderResourceView*) and its size, for the monitor
void* GetMirrorTexture(int* width, int* height);
// The menu panel is open in the headset
bool MenuOpen();
// Closes it, once the button that was pressed in it is let go (the game would take the press for a shot or a roll)
void CloseMenu();
// The SDL joystick fed by the headset's controllers (-1: none)
int32_t VirtualGamepadId();
} // namespace VR

extern "C" {
#endif

// True while rendering stereoscopically to a VR headset
bool VR_IsActive(void);
// Reports the roll of the gameplay camera for the current frame, so VR can keep the horizon level
void VR_SetCameraRoll(float degrees);
// Tangent of the angle from the middle of the 2D screen to its top edge
float VR_ScreenHalfHeightTan(void);
// The SDL joystick fed by the headset's controllers (-1: none)
int32_t VR_VirtualGamepadId(void);

#ifdef __cplusplus
}
#endif
