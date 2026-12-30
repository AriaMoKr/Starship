#pragma once

// @mobile: this device's camera, for AR (ArTable.h): its picture, and what Google's AR service finds out with it: where the device is in the
// room, and where there is a table. The app's Java part runs the service (ArCamera.java).

#ifdef HANDHELD

#include "port/vr/VRMarkers.h"

#include <cstdint>
#include <string>

namespace ArCamera {

enum class Is { Off, Starting, Running, Failed };
enum class Trouble { None, Dark, Fast, Bare }; // why it doesn't know where it is: no light, moved too fast, nothing to hold on to

// What it sees. (Everything in meters, in a space that belongs to the room: y points up)
struct Look {
    bool picture = false; // there is one
    bool tracked = false; // it knows where it is
    Trouble trouble = Trouble::None;
    XrPosef eye = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} }; // where: x to the right of the screen, y to its upper edge
    XrFovf fov = { -0.55f, 0.55f, 0.37f, -0.37f };    // how much of the room the screen shows (radians)
    bool surface = false; // the line of sight that was asked for meets something level that it knows, as a table: there
    XrVector3f at = {};
    bool rough = false; // so high is most of what's in the middle of the screen, as far as the depth picture tells it
    float height = 0.0f;
    bool exact = false; // so high is the table right now, around the point that was asked for: the depth picture is sure about it
    float level = 0.0f;
    bool taken = false;  // it has just taken a place
    bool placed = false; // that one is known, and it's there
    XrPosef place = { { 0.0f, 0.0f, 0.0f, 1.0f }, {} };
    bool gone = false; // or it's lost for good
    bool marked = false; // printed markers lie on the table, and it knows where they are now
    VR::Markers markers;
    float ago = 0.0f; // so long ago one of them was in the picture (seconds)
};

// What the game asks for with a picture
struct Ask {
    bool find = false;    // whether the line from one point through another meets a level surface
    bool take = false;    // the second point is the miniature's place from now on
    bool measure = false; // how high the things in the middle of the screen are. (That's some more work for the device)
    XrVector3f from = {}, to = {};
    float lowest = 0.0f, highest = 0.0f; // only surfaces between these heights count
    bool level = false;                  // how high the table is right now, around this point and between these heights
    XrVector3f around = {};
    float low = 0.0f, high = 0.0f;
    bool marks = false; // whether printed markers lie there, and where
};

// Asks for it, or gives it back. byHand: the player has just chosen it (it's tried again, even if it has brought down the app before)
void Want(bool on, bool byHand);
Is State();
std::string Words(); // what's going on, or what's wrong

// With each picture of the game, and with its OpenGL
const Look& Next(int width, int height, const Ask& ask);
// Fills the window with the camera's picture, and the game's in front of it (0: none. As the interpreter draws it: upside down, its
// colours multiplied with their alpha). share: how much of the game's is there
void Show(uint32_t game, float share, int width, int height);

// For tests, instead of the device's own: STARSHIP_COOP_TEST_TABLE=fly, hand, rough, drift or marks (see CoopTest.c)
bool MadeUp();

} // namespace ArCamera

#endif
