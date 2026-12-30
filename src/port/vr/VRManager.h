#pragma once

// VR, the way Starship-VR draws it (SgtBilko76's Quest port, RionRage edition, tuned on the Steam Frame): OpenXR on
// libultraship's renderer, Direct3D 11 on Windows and OpenGL ES on the Quest itself. Each eye runs the game's frame with
// the eye's own projection; 2D (HUD, menus, briefings) goes on a virtual screen in front of the player; stars, suns and
// backdrops sit at infinity. The co-op game's renderer does the drawing, so the post effects and lights are the same as
// on the monitor (OpenGL ES has the lights only).

#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "VRShows.h"

// @quest: the game runs on the headset itself: there is no monitor, nor other players on one. (A PC build with VR_OPENGL
// does as if, to try the Quest's way of drawing there. The app for phones and tablets has no VR: HANDHELD)
#if (defined(__ANDROID__) && defined(ENABLE_VR)) || defined(VR_OPENGL)
#define VR_STANDALONE 1
#endif

#ifdef __cplusplus
#include <libultraship/libultraship.h>
namespace Fast {
class Interpreter;
}

namespace VR {
// Starts OpenXR on the renderer's Direct3D 11 device and context (with OpenGL: on the current context, and both are
// nullptr). False: no headset / runtime (the game stays on the monitor).
bool Init(void* device, void* context);
void Shutdown();
bool IsActive();
// The headset's refresh rate (Hz)
uint32_t GetRefreshRate();
// @vrcoop: Auto resolution: the share (0.5-1) of the headset's resolution the game renders at (scaled up to the full size)
void SetAutoResolutionScale(float scale);
// @quest: STARSHIP_COOP_TEST_TIMES=1 (see CoopTest.c): the time since the last call went into this part of the work. Once
// a second the log tells how much each part took
enum class Part { Step, Between, Wait, LeftEye, RightEye, Finish, Count };
void TimePart(Part part);

// One headset frame: both eyes run commands (with the given frame smoothing). Returns false if the headset showed
// nothing (not worn, paused).
bool RenderFrame(Fast::Interpreter* interpreter, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtxReplacements);
// @ar: The live view (VRLive.h): if a tablet watches, the miniature as its camera sees it when this step is over (at that
// time). Once in each of the game's steps, after its first headset frame
void DrawLive(Fast::Interpreter* interpreter, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& mtxReplacements,
              std::chrono::steady_clock::time_point time);
// ... and the game's sound for it, as soon as it's made: so many frames, with so many samples in each of them (channels)
void GameSound(const int16_t* samples, int frames, int channels);
// Called once per game frame, before the game works it out, and after its headset frames. (@lan: while the game waits for
// others, the last one's headset frames are drawn again and again, without the first call)
void BeginGameFrame();
void EndGameFrame();
// The left eye's last picture (an ID3D11ShaderResourceView*) and its size, for the monitor (OpenGL: always nullptr)
void* GetMirrorTexture(int* width, int* height);
// The menu panel is open in the headset
bool MenuOpen();
// Opens it with the next frame
void OpenMenu();
// Closes it, once the button that was pressed in it is let go (the game would take the press for a shot or a roll)
void CloseMenu();
// @lan: there's a note that the player has to see, and notes only show in the menu: opens it for so many seconds, if it isn't
// open anyway. If the player uses it meanwhile, it stays open. 0: the note isn't needed any more
void ShowNote(double seconds);
// The menu tells whether the pointer is on something that can be pressed. (Only the headset's counts, not the monitor's)
void MenuHovers(bool something);
// The SDL joystick fed by the headset's controllers (-1: none)
int32_t VirtualGamepadId();
// @ar: AR (the game in the player's own room, gVR.AR): the headset can do it
bool HasRoom();
// @ar: puts the window and the miniature back to where they are at first
void PutRoomBack();
// @ar: pictures from outside, with the player and their room in them (VROutside.h): the player shows where the camera
// and the table are. Whether that has been done, and what the menu says about it
void SetUpOutside();
bool OutsideReady();
const char* OutsideText();
// Whether anything needs that: the live view finds out by itself where all is, as long as it can use the headset's cameras
bool OutsideUseful();
// @ar: what the menu says about the live view
std::string LiveText();
// @table: and about the common table, in a game together (otherwise empty)
std::string TableText();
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
