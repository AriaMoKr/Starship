// @lan: sine, cosine and the arctangent, with the same result on every system.
//
// Copies of the game that play together have to calculate exactly the same. Adding, multiplying, dividing and square
// roots are rounded in the same way by every processor, but these functions come from each system's own library, and those
// don't agree on the last digit: after half a second, a PC with Windows and one with Linux are in two different games.
// (That the game needs no others, and which places draw random numbers in an order of the compiler's choice, was found out
// by Clodmony for https://github.com/Clodmony/starship-coop)
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Only while a game together is running, and in recorded test flights with STARSHIP_COOP_SAME_MATH=1. Otherwise the game
// calculates with the system's functions, as ever
extern bool gCoopSameMath;

float CoopMath_Sin(float x);
float CoopMath_Cos(float x);
float CoopMath_Atan(float x);
float CoopMath_Acos(float x);

#ifdef __cplusplus
}
#endif
