// @coop: save states. A state is a copy of every variable the game itself has (the game's code puts them in the
// .gdata and .gbss sections, see SaveStateSections.h), taken between frames, when neither the game nor its audio is
// running. Loading copies it back, so everything is exactly as it was: positions, enemies, shots, health, music.
// It's kept in memory until the game closes: the addresses inside it are only good for this run.
#include <libultraship/libultraship.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
#include "port/notification/notification.h"
#include "port/interpolation/FrameInterpolation.h"
#include "port/net/CoopNet.h"

extern "C" void* SaveState_SaveFileData(size_t* size);
extern "C" int32_t* Coop_ViewFrames(void); // (four of them, fox_game.c)
#ifdef STARSHIP_ELF_SECTIONS // (CMakeLists.txt)
extern "C" uint8_t __start_gdata[], __stop_gdata[], __start_gbss[], __stop_gbss[]; // (from the linker)
#endif

namespace {

struct Section {
    uint8_t* start = nullptr;
    size_t size = 0;
};

bool FindSection(const char* name, Section& out) {
#ifdef STARSHIP_ELF_SECTIONS
    const bool isData = strcmp(name, ".gdata") == 0;
    out.start = isData ? __start_gdata : __start_gbss;
    out.size = isData ? (__stop_gdata - __start_gdata) : (__stop_gbss - __start_gbss);
    return out.size > 0;
#endif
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

// @lan: the game as it was right after it was opened. Most of it is empty, so only the pages with something in them are
// kept
constexpr size_t kPage = 4096;
std::vector<uint8_t> sFreshData, sFreshPages;
std::vector<size_t> sFreshPlaces; // where in .gbss these pages belong
size_t sFreshSize = 0;            // of .gbss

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

// @lan: before the first step. When people start to play together, every copy of the game goes back to this (CoopNet.cpp),
// so that nothing is left of what was played before. Returns false in builds that can't do it
extern "C" bool GameState_KeepFresh(void) {
    Section data;
    Section bss;
    if (!FindSection(".gdata", data) || !FindSection(".gbss", bss)) {
        return false;
    }
    sFreshData.assign(data.start, data.start + data.size);
    sFreshPages.clear();
    sFreshPlaces.clear();
    sFreshSize = bss.size;
    static const uint8_t sEmpty[kPage] = {};
    for (size_t at = 0; at < bss.size; at += kPage) {
        const size_t size = (std::min)(kPage, bss.size - at);
        if (memcmp(bss.start + at, sEmpty, size) != 0) {
            sFreshPlaces.push_back(at);
            sFreshPages.insert(sFreshPages.end(), bss.start + at, bss.start + at + size);
            sFreshPages.resize(sFreshPlaces.size() * kPage);
        }
    }
    SPDLOG_INFO("Fresh game: {} KB kept, of {} KB", (sFreshData.size() + sFreshPages.size()) / 1024,
                (data.size + bss.size) / 1024);
    return true;
}

// Between two steps. The save file goes back as well, whoever calls this has to fill it
extern "C" bool GameState_GoBack(void) {
    Section data;
    Section bss;
    if (!FindSection(".gdata", data) || !FindSection(".gbss", bss) || (sFreshData.size() != data.size) ||
        (sFreshSize != bss.size)) {
        return false;
    }
    int32_t frames[4];
    memcpy(frames, Coop_ViewFrames(), sizeof(frames));
    memcpy(data.start, sFreshData.data(), data.size);
    memset(bss.start, 0, bss.size);
    for (size_t i = 0; i < sFreshPlaces.size(); i++) {
        memcpy(bss.start + sFreshPlaces[i], sFreshPages.data() + i * kPage, (std::min)(kPage, bss.size - sFreshPlaces[i]));
    }
    memcpy(Coop_ViewFrames(), frames, sizeof(frames));
    return true;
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
    if (CoopNet_IsOn()) {
        Note("not while playing together", "the others' games would go on");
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
#ifdef HANDHELD
        Note("saved", "the menu takes you back to it"); // @mobile
#else
        Note("saved", "F7 loads it");
#endif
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
