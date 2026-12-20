// @coop: what the save state (SaveState.cpp) needs from the game side
#include "global.h"

// The save file stays as it is when a state is loaded (unlocks, medals and records earned since aren't lost)
void* SaveState_SaveFileData(size_t* size) {
    *size = sizeof(gSaveFile);
    return &gSaveFile;
}
