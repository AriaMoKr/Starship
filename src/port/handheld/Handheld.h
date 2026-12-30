#pragma once

// @mobile: the game as an app for phones and tablets (HANDHELD: Android without a headset, see android/README.md). There is no
// window, no keyboard and no mouse. The menu is a panel that lies over the picture, large enough for a finger, and a gamepad can
// use it with a pointer. The app's Java part (android/mobile, MobileActivity.java) tells what happens outside of the game.

#ifdef HANDHELD

#ifdef __cplusplus
#include <functional>
#include <string>

namespace Handheld {
// Before the window is made: how large things have to be here, and what OpenGL has to be able to do
void BeforeWindow();
// The menu takes its place on top of the picture
void AfterWindow();
bool MenuOpen();
// Closes it, when it has been drawn to its end. (The game gets its buttons back as soon as nothing that was pressed in the menu is down
// any more: it would take that for a shot)
void CloseMenu();
// The game gets no buttons while the player chooses a place on the table (ArTable.h), and until all of them are up afterwards
void BlockGame();
// How far a stick is pushed now (SDL_GameControllerAxis), from -1 to 1, without its middle. Of several gamepads the one that's pushed the most
float Stick(int axis);
// The share of the screen's width at the left and at the right that a camera or a round corner takes, in the menu's pixels
float InsetLeft();
float InsetRight();
float ScreenInset(); // (the larger one, in the screen's own)
// How wide the menu's top row is, with all its names. On a small screen the menu gets smaller, so that it fits
void TopRowNeeds(float width);
// Asks for some words with the system's own keyboard. The answer comes later, or not at all
void AskText(const std::string& title, const std::string& start, std::function<void(const std::string&)> answer);
// Whether the player flies with the fingers (TouchPad.h): then the app keeps the system's own swipes from the edges out of it
void FingersFly(bool on);
} // namespace Handheld

extern "C" {
#endif

// Whether the player has just come back from another app, or from a screen that was off. (Only once, and only in the first second)
bool Handheld_WasAway(void);

#ifdef __cplusplus
}
#endif

#endif
