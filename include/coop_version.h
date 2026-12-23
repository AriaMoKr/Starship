#pragma once

// Starship: Co-op Unleashed - version and where updates come from. Bump COOP_VERSION for every GitHub release; the
// release's tag must be "v" + this number (for example v0.9.0) for the in-game update check to compare them.
#define COOP_PRODUCT_NAME "Starship: Co-op Unleashed"
#define COOP_SUBTITLE "Star Fox 64 - 2 to 4 Player Campaign Co-op"
#define COOP_VERSION "0.9.6.1"
#define COOP_VERSION_LABEL "v0.9.6.1 Public Beta"
// @vrcoop: this fork checks its own releases. Co-op Unleashed's would offer its installer, which has no VR, and the
// update installs it over this build (CoopUpdate.cpp starts it with /D= this game's folder).
#define COOP_GITHUB_REPO "AriaMoKr/Starship"
