#pragma once

// Starship: Co-op Unleashed - version and where updates come from. Bump COOP_VERSION for every GitHub release; the
// release's tag must be "v" + this number (for example v0.9.0) for the in-game update check to compare them. The Android
// apps take their version from here too (build.gradle in android/app, android/mobile and android/view), and
// packaging/make_downloads.py the downloads' names.
#define COOP_PRODUCT_NAME "Starship: Co-op Unleashed"
#define COOP_SUBTITLE "Star Fox 64 - 2D / 3D / VR Combo: up to 4 players on one PC"
#define COOP_VERSION "1.5"
#define COOP_VERSION_LABEL "v1.5, AriaMoKr's fork"
// @vrcoop: this fork checks its own releases. An update from Co-op Unleashed's would install RionRage's build over this
// one (CoopUpdate.cpp starts the installer with /D= this game's folder), and this fork's changes would be gone.
#define COOP_GITHUB_REPO "AriaMoKr/Starship"
