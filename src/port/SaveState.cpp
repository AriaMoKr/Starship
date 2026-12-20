// @coop: save states. A state is a copy of every variable the game itself has (the game's code puts them in the
// .gdata and .gbss sections, see SaveStateSections.h), taken between frames, when neither the game nor its audio is
// running. Loading copies it back, so everything is exactly as it was: positions, enemies, shots, health, music.
// It's kept in memory until the game closes: the addresses inside it are only good for this run.
#include <libultraship/libultraship.h>
#include <cstdlib>
#include <cstring>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
#include "port/notification/notification.h"
#include "port/interpolation/FrameInterpolation.h"

extern "C" void* SaveState_SaveFileData(size_t* size);

namespace {

struct Section {
    uint8_t* start = nullptr;
    size_t size = 0;
};

bool FindSection(const char* name, Section& out) {
#ifdef _WIN32
    auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        char n[9] = {};
        memcpy(n, sec->Name, 8);
        if (strcmp(n, name) == 0) {
            out.start = base + sec->VirtualAddress;
            out.size = sec->Misc.VirtualSize;
            return out.size > 0;
        }
    }
#endif
    return false;
}

std::vector<uint8_t> sState;
int sRequest = 0; // 1 save, 2 load

void Note(const char* what, const char* detail) {
    Notification::Emit({ .prefix = "Save state:",
                         .message = what,
                         .messageColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
                         .suffix = detail,
                         .suffixColor = ImVec4(0.7f, 0.7f, 0.7f, 1.0f),
                         .remainingTime = 2.5f });
}

} // namespace

extern "C" void SaveState_Request(int what) {
    sRequest = what;
}

extern "C" bool SaveState_Have(void) {
    return !sState.empty();
}

// Called at the very start of a frame (Game.cpp), before the game or its audio runs
extern "C" void SaveState_Run(void) {
    // (test: STARSHIP_SAVESTATE_TEST=1 saves after 10 seconds, then loads it every 8 seconds)
    static const bool sTest = (getenv("STARSHIP_SAVESTATE_TEST") != nullptr);
    static int sFrames = 0;
    if (sTest) {
        sFrames++;
        if (sFrames == 300) {
            sRequest = 1;
        } else if ((sFrames > 300) && ((sFrames - 300) % 240 == 0)) {
            sRequest = 2;
        }
    }
    int what = sRequest;
    sRequest = 0;
    if (what == 0) {
        return;
    }
    Section data;
    Section bss;
    if (!FindSection(".gdata", data) || !FindSection(".gbss", bss)) {
        Note("not available", "in this build");
        return;
    }
    if (what == 1) {
        sState.resize(data.size + bss.size);
        memcpy(sState.data(), data.start, data.size);
        memcpy(sState.data() + data.size, bss.start, bss.size);
        Note("saved", "F7 loads it");
        SPDLOG_INFO("Save state: saved {} KB", sState.size() / 1024);
        return;
    }
    if (sState.size() != data.size + bss.size) {
        Note("nothing saved yet", "F5 saves one");
        return;
    }
    size_t saveSize = 0;
    void* save = SaveState_SaveFileData(&saveSize);
    std::vector<uint8_t> keep(static_cast<uint8_t*>(save), static_cast<uint8_t*>(save) + saveSize);
    memcpy(data.start, sState.data(), data.size);
    memcpy(bss.start, sState.data() + data.size, bss.size);
    memcpy(save, keep.data(), saveSize);
    FrameInterpolation_DontInterpolateCamera();
    Note("loaded", "");
    SPDLOG_INFO("Save state: loaded");
}
