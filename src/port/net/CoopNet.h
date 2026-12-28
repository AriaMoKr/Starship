// @lan: up to four people play together in the home network, each with a copy of the game: PCs, and later headsets too.
// Every copy works out the whole game by itself, and only the button presses travel (Lockstep.h). For that, all of them
// have to begin in the same way: at the start they go back to how the game was when it had just been opened, and take the
// host's random numbers, its settings that change the game (CoopNetSettings.h) and its save file.
//
//   host                 the others
//   waits                look for games in the home network (or get an address), and join
//   starts        -->    everybody begins at the title screen, and from there on they're in the same game
//
// For tests (tests/coop_repeat_test.py --net), copies on one PC, which nobody else in the network can reach:
//   STARSHIP_NET=host | join             the first one waits for the second, and starts at once
//   STARSHIP_NET=menu                    neither: somebody uses the menu, but only copies on this device find each other
//   STARSHIP_NET_PORT=<port>             instead of the usual one
//   STARSHIP_NET_COPIES=<n>              the host waits for so many copies, itself included (2)
//   STARSHIP_NET_ALL=1                   others in the network can reach it after all, for a test with two devices
//   STARSHIP_NET_ADDRESS=<address>       where the host is (otherwise the second copy looks for it)
//   STARSHIP_NET_LINE=<ms>/<ms>/<%>      a bad connection: so long a message takes, up to so much longer, so many get lost
//   STARSHIP_NET_BEFORE=<level>/<s>      this copy flies that level by itself first, for so many seconds
//   STARSHIP_NET_LEAVE=<step>            the second copy leaves after so many steps, and both start together once more; only
//                                        then the flight is recorded
//   STARSHIP_NET_NAP=<step>/<s>          this copy stands still for so many seconds, as a headset that was taken off
//   STARSHIP_NET_TWIST=1                 this copy's test pilot turns the stick around. The pilots think for all players in
//                                        every copy, and this is something that the others only learn over the network
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---- For the game's main loop (Game.cpp) ----
// False: the others' buttons for the next step aren't here yet. Then the last picture stays, and it's asked again
bool CoopNet_StepIsReady(void);
// The picture is only shown once more (Engine.cpp)
bool CoopNet_IsHolding(void);
// The game had to wait for the others just now, or takes more time so that they come closer. How many pictures it shows then
// says nothing about how fast this device is (Engine.cpp)
bool CoopNet_HadToWait(void);
// Before the program ends: the others get what they still need
void CoopNet_Close(void);

// ---- For the game's own code ----
bool CoopNet_IsOn(void); // a game together is running
// Whose view this copy shows: 0 to 3, or -1 without a game together
int32_t CoopNet_OwnPlayer(void);
// How many controllers take part, or 0 without a game together
int32_t CoopNet_Players(void);
// What the players can see decides what stays in the game: objects that are out of sight are removed. So that has to be
// the same in every copy. If anybody wears a headset, all copies keep what one can see there: everything around. (Without
// a game together it goes by this device's own headset, and the miniature that AR shows, as before)
bool CoopNet_SeesAround(void);
bool CoopNet_SeesAll(void);
// The save file is the host's: only the host's game writes it
bool CoopNet_KeepsSave(void);
// A test (STARSHIP_NET) hasn't started yet
bool CoopNet_IsWaiting(void);
// The level that a test flies before that, or NULL
const char* CoopNet_TestBefore(void);
// Somebody will leave, and there will be another game together after this one
bool CoopNet_TestGoesOn(void);
// The settings, see CoopNetSettings.h. (global.h puts them in the place of the CVar functions in the game's code)
int32_t CoopNet_GetInteger(const char* name, int32_t usual);
float CoopNet_GetFloat(const char* name, float usual);
void CoopNet_SetInteger(const char* name, int32_t value);
void CoopNet_SetFloat(const char* name, float value);

#ifdef __cplusplus
}
#endif
