#pragma once

// @mobile: the buttons on the screen of a phone or tablet, for flying without a gamepad. The left thumb steers: the stick is wherever it
// comes down. The right thumb has the laser (held: it charges), and bomb, brake and boost around it. The two buttons above the thumbs tilt
// the ship while they're held, and a short tap rolls it. Outside of the flight only those are there that do something, and they say what:
// "Skip" in the intro, "OK" and "Back" in the menus. As soon as somebody uses a gamepad or a keyboard they go, and a touch brings them back.

#ifdef HANDHELD

#ifdef __cplusplus
#include <libultraship/libultraship.h>

namespace TouchPad {

// Draws them, over the game and under the menu
class Window : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override {};
    void DrawElement() override {};
    void UpdateElement() override {};
    void Draw() override;
};

// An event of SDL's, as soon as it comes in: fingers, and whether somebody uses something else to play. (Called in Android's threads)
void Watch(const SDL_Event* event);
// The entries for the menu
void DrawMenu();

} // namespace TouchPad

extern "C" {
#endif

// What the player can do at the moment
enum {
    TOUCH_NOTHING,      // just watch
    TOUCH_FLIGHT,       // fly, and pause
    TOUCH_FLIGHT_ON,    // fly. (It can't be paused now, or not by this player)
    TOUCH_ARRIVAL,      // the same, but START skips the scene in which Star Wolf arrives
    TOUCH_PAUSE,        // go on with the flight, or give up
    TOUCH_SKIP,         // skip a scene
    TOUCH_BRIEFING,     // the same, or go on to what's said next
    TOUCH_START,        // the title screen
    TOUCH_GO_ON,        // a page that one can only leave
    TOUCH_MENU,         // choose something, or go back
    TOUCH_SOUND,        // the same, and hear how it sounds
    TOUCH_MUSIC,        // choose a piece of music
    TOUCH_MAP,          // look around, and go to the next planet
    TOUCH_MAP_COURSE,   // the same, or do something else: another course, or the last level again
    TOUCH_COURSES,      // what else to do there
    TOUCH_MAP_SELECTOR, // choose a planet (Cheats > Level Selector), and its second part
};
s32 TouchPad_Scene(void); // (Scene.c)

// Adds what the fingers do to what a gamepad does. Called once in every step of the game, for the player of this device
void TouchPad_Read(OSContPad* pad);

#ifdef __cplusplus
}
#endif

#endif
