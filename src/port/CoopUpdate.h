#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// @coop: ask GitHub whether a newer Starship: Co-op Unleashed release is out and, if so, offer to install it.
// manual = true when the player pressed "Check for updates now" (then "you're up to date" and errors are shown too).
void CoopUpdate_StartCheck(bool manual);

#ifdef __cplusplus
}
#endif
