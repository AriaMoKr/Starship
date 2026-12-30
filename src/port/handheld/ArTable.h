#pragma once

// @mobile: AR on a phone or tablet: the game stands on the player's own table, as a miniature in the picture of the device's camera. It's
// the headset's miniature (port/vr/VRMiniature.h), in the levels that have one (VR_ARMode in fox_vrstate.c). Everything else fills the
// screen as always. The player points the device at the table, and a tap puts the miniature there. When the device loses its place, the
// game waits until it has found it again.

#ifdef HANDHELD

#include <libultraship/libultraship.h>
#include <SDL2/SDL.h>

#include <unordered_map>

namespace Fast {
class Fast3dWindow;
}

namespace ArTable {

// Before each of the game's steps
void Step();
// The game draws the miniature now, for a camera that isn't its own (VR_Showing)
bool Shows();
// How much of the miniature the game's own fades to and from black leave
void SetGameShare(float share);
// Where the device is, as part of the miniature: game units, from its origin
void Viewer(float* x, float* y, float* z);
// The player chooses the place: fingers and gamepad are for that. (Android's threads ask this, too)
bool Places();
// The device doesn't know where it is, or where the miniature is
bool Lost();

// With each picture. True: the camera's picture is in it, so Draw has to make it
bool Pass(Fast::Fast3dWindow& window);
bool Draw(Fast::Fast3dWindow& window, Gfx* commands, const std::unordered_map<Mtx*, MtxF>& matrices);

// An event of SDL's, as soon as it comes in. (Called in Android's threads)
void Watch(const SDL_Event* event);
// Somebody wants to go back: ends the choosing of a place, if that's what they're at
bool Back();

// What to do, and where the miniature will stand
class Window : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override {};
    void DrawElement() override {};
    void UpdateElement() override {};
    void Draw() override;
};

// The entries for the menu
void DrawMenu();

} // namespace ArTable

#endif
