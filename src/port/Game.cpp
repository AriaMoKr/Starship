#include <libultraship.h>

#include <Fast3D/interpreter.h>
#include "Engine.h"
#include "vr/VRManager.h"
#include "net/CoopNet.h"

extern "C" {
#include <sf64mesg.h>
#include <sf64thread.h>
    void Main_SetVIMode(void);
    void Main_Initialize(void);
    void Main_ThreadEntry(void* arg);
    void Lib_FillScreen(u8 setFill);
    void Graphics_ThreadUpdate();
    void AudioThread_CreateTask();
}

extern "C"
void Graphics_PushFrame(Gfx* data) {
    GameEngine::ProcessGfxCommands(data);
}

extern "C" void Timer_Update();
extern "C" void SaveState_Run(void);

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <unistd.h>
#include <spdlog/spdlog.h>
#endif

// @coop: set when the player count changed: once the window closes and everything is saved, the game starts again
// (the new count needs a fresh start). See CoopRestartTick in notification.cpp
extern "C" bool gCoopRestartAfterExit = false;

static void Coop_Relaunch([[maybe_unused]] char** argv) {
#ifdef _WIN32
    wchar_t exe[MAX_PATH];
    wchar_t dir[MAX_PATH];
    if ((GetModuleFileNameW(nullptr, exe, MAX_PATH) == 0) || (GetCurrentDirectoryW(MAX_PATH, dir) == 0)) {
        return;
    }
    std::wstring cmd = GetCommandLineW(); // same arguments as this run
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
#elif defined(__linux__) && !defined(__ANDROID__)
    // In this one's place: start.sh and the AppImage wait for this process, and clean up when it ends
    char exe[4096];
    const ssize_t length = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (length > 0) {
        exe[length] = '\0';
        // A thread writes the log, and the last part of the file is still in memory. Both end here
        spdlog::default_logger()->flush();
        spdlog::shutdown(); // (waits until the thread is through)
        execv(exe, argv);
    }
#endif
}

#ifdef _WIN32
// Laptops with two graphics chips start a game on the slow one unless it asks for the other. These exports ask the
// NVIDIA and AMD drivers for the fast one. That's also the one a headset is on, and VR needs the game on the same one.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

void push_frame() {
    // @lan: without the others' buttons for the next step it can't be taken. The window goes on showing the last picture
    if (!CoopNet_StepIsReady()) {
        Graphics_PushFrame(gGfxPool->masterDL);
        return;
    }
    VR::BeginGameFrame();
    SaveState_Run(); // (between frames: nothing of the game's is running)
    Graphics_ThreadUpdate();
    GameEngine::StartAudioFrame();
    GameEngine::Instance->StartFrame();
    Timer_Update();
    // thread5_iteration();
    GameEngine::EndAudioFrame();
}

#ifdef _WIN32
int SDL_main(int argc, char **argv) {
#else
#if defined(__cplusplus) && defined(PLATFORM_IOS)
extern "C"
#endif
int main(int argc, char *argv[]) {
#endif
    GameEngine::Create();
#if defined(VR_STANDALONE) || defined(HANDHELD)
    if (!GameEngine::HasGameData()) {
        return 0; // @quest: the player has read the note that says so
    }
#endif
    Main_SetVIMode();
    Lib_FillScreen(1);
    Main_Initialize();
    Main_ThreadEntry(NULL);
    while (WindowIsRunning()) {
        push_frame();
    }
    CoopNet_Close();
    GameEngine::Instance->Destroy();
    if (gCoopRestartAfterExit) {
        Coop_Relaunch(argv);
    }
    return 0;
}