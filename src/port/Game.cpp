#include <libultraship.h>

#include <Fast3D/interpreter.h>
#include "Engine.h"
#include "port/vr/vr.h"

#include <cstring>

extern "C" {
#include <sf64mesg.h>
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
#endif

// @coop: set when the player count changed: once the window closes and everything is saved, the game starts again
// (the new count needs a fresh start). See CoopRestartTick in notification.cpp
extern "C" bool gCoopRestartAfterExit = false;

static void Coop_Relaunch() {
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
#endif
}

#if defined(__ANDROID__)
// src/port/AndroidBootstrap.cpp - first-boot APK asset extraction + ROM discovery.
extern "C" void Android_Bootstrap(void);
#endif

// src/port/Engine.cpp - releases OpenXR on quit so no runtime thread outlives the window.
extern "C" void GameEngine_TerminateVr(void);

#ifdef _WIN32
// Hybrid laptops default OpenGL to the power-saving iGPU, whose drivers are the most common source
// of context-creation failures (VR forces the OpenGL backend, so every VR player is exposed). These
// exports tell the NVIDIA / AMD drivers to run this process on the discrete GPU instead.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

void push_frame() {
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
#if defined(__ANDROID__)
    // First-boot APK asset extraction + ROM discovery. Runs before anything asks the app directory
    // for a file, because on a fresh install it is empty.
    Android_Bootstrap();
#endif
    // VR enable decision: --vr forces VR on, --novr forces it off, otherwise auto-enable when a
    // headset is connected. Must run before GameEngine::Create() so the constructor can force the
    // OpenGL backend (OpenXR binds to WGL) before the window is created.
    {
        bool forceVr = false, forceNoVr = false;
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--vr") == 0) {
                forceVr = true;
            } else if (strcmp(argv[i], "--novr") == 0) {
                forceNoVr = true;
            }
        }
        if (forceVr || (!forceNoVr && vr_headset_present())) {
            vr_request_enable();
        }
    }

    GameEngine::Create();
    Main_SetVIMode();
    Lib_FillScreen(1);
    Main_Initialize();
    Main_ThreadEntry(NULL);
    while (WindowIsRunning()) {
        push_frame();
    }
    GameEngine::Instance->Destroy();
    GameEngine_TerminateVr(); // release OpenXR last so no runtime thread keeps the process alive
    if (gCoopRestartAfterExit) {
        Coop_Relaunch();
    }
    return 0;
}
