#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <array>
#include <map>
#include "CoopGamepads.h"
#include <string>
#include <vector>
#include <SDL2/SDL.h>
#include "ui/ImguiUI.h"
#include "CoopUpdate.h"
#include "StringHelper.h"

#include "extractor/GameExtractor.h"
#include "libultraship/src/Context.h"
#include "libultraship/src/controller/controldevice/controller/mapping/ControllerDefaultMappings.h"
#include "resource/type/ResourceType.h"
#include "resource/importers/AnimFactory.h"
#include "resource/importers/ColPolyFactory.h"
#include "resource/importers/EnvSettingsFactory.h"
#include "resource/importers/GenericArrayFactory.h"
#include "resource/importers/HitboxFactory.h"
#include "resource/importers/LimbFactory.h"
#include "resource/importers/MessageFactory.h"
#include "resource/importers/MessageLookupFactory.h"
#include "resource/importers/ObjectInitFactory.h"
#include "resource/importers/ScriptCommandFactory.h"
#include "resource/importers/ScriptFactory.h"
#include "resource/importers/SkeletonFactory.h"
#include "resource/importers/Vec3fFactory.h"
#include "resource/importers/Vec3sFactory.h"

#include "resource/importers/audio/AudioTableFactory.h"
#include "resource/importers/audio/BookFactory.h"
#include "resource/importers/audio/DrumFactory.h"
#include "resource/importers/audio/EnvelopeFactory.h"
#include "resource/importers/audio/InstrumentFactory.h"
#include "resource/importers/audio/LoopFactory.h"
#include "resource/importers/audio/SampleFactory.h"
#include "resource/importers/audio/SoundFontFactory.h"

#include "port/interpolation/FrameInterpolation.h"
#include "port/vr/VRManager.h"
#include "port/handheld/Handheld.h"
#include "port/handheld/ArTable.h"
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#endif
#ifdef __ANDROID__
#include <unistd.h> // chdir
#endif
#include <chrono>
#include <thread>
#include <Fast3D/Fast3dWindow.h>
#include <DisplayListFactory.h>
#include <TextureFactory.h>
#include <MatrixFactory.h>
#include <BlobFactory.h>
#include <VertexFactory.h>
#include "audio/GameAudio.h"
#include "port/patches/DisplayListPatch.h"
#include "port/mods/PortEnhancements.h"

#include <Fast3D/interpreter.h>
#include <filesystem>

#ifdef __SWITCH__
#include <port/switch/SwitchImpl.h>
#endif

namespace fs = std::filesystem;

extern "C" {
bool prevAltAssets = false;
bool gEnableGammaBoost = true;
#include <sf64thread.h>
#include <macros.h>
#include "port/net/CoopNet.h"
#include "port/net/CoopMath.h"
#include "sf64audio_provisional.h"
void AudioThread_CreateNextAudioBuffer(int16_t* samples, uint32_t num_samples);
}

std::vector<uint8_t*> MemoryPool;
GameEngine* GameEngine::Instance;

GameEngine::GameEngine() {
#ifdef _WIN32
    // Xbox controllers and those like them: SDL 2 reads them as raw input data, but on a PC with Windows' new GameInput service
    // nothing ever arrived that way: the controller was there, and silent. XInput works. (SDL 3 has it like this by default.
    // An environment variable SDL_JOYSTICK_RAWINPUT=1 still brings the other way back)
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
#endif

    // Initialize context properties early to recognize paths properly for non-portable builds
    this->context = Ship::Context::CreateUninitializedInstance("Starship", "ship", "starship.cfg.json");

#ifdef __ANDROID__
    // @quest: the test pilots write their log where the program was started. For an app that is no place to write to
    if (getenv("STARSHIP_COOP_AUTOTEST") != nullptr) {
        chdir(Ship::Context::GetAppDirectoryPath().c_str());
    }
#endif

#ifdef __SWITCH__
    Ship::Switch::Init(Ship::PreInitPhase);
    Ship::Switch::Init(Ship::PostInitPhase);
#endif

    std::vector<std::string> archiveFiles;
#if defined(VR_STANDALONE) || defined(HANDHELD)
    // @quest: (a test flight has a folder of its own, but the game data is in the app's)
    const std::string main_path = Ship::Context::LocateFileAcrossAppDirs("sf64.o2r");
#else
    const std::string main_path = Ship::Context::GetPathRelativeToAppDirectory("sf64.o2r");
#endif
    const std::string assets_path = Ship::Context::LocateFileAcrossAppDirs("starship.o2r");

#ifdef _WIN32
    // @vrcoop: the terminal window shows how far the extraction of a ROM is, so it opens only while there is no game
    // data yet. It used to open at every start, and a click into it while the game was starting held the game up.
    if (!std::filesystem::exists(main_path)) {
        AllocConsole();
    }
#endif

    // @coop: a ROM the installer copied in as baserom.z64 is extracted right away, with no file picker
    const std::string installedRom = Ship::Context::GetPathRelativeToAppDirectory("baserom.z64");

    if (std::filesystem::exists(main_path)) {
        archiveFiles.push_back(main_path);
#if defined(VR_STANDALONE) || defined(HANDHELD)
    } else {
        // @quest: nothing can be extracted on the headset: Create says what is missing and where it goes
        // @mobile: the app has read the ROM before it starts the game (SetupActivity.java)
    }
#else
    } else if (std::filesystem::exists(installedRom) && GenAssetFileFromPath(installedRom)) {
        archiveFiles.push_back(main_path);
    } else {
        if (ShowYesNoBox("Starship - Asset Extraction", "Please provide a Starfox 64 ROM.\n\nSupported Versions:\nUS 1.0\nUS 1.1\n\nAssets will be extracted into an O2R file.") == IDYES) {
            if(!GenAssetFile()){
                ShowMessage("Error", "An error occured, no O2R file was generated.\n\nExiting...");
                exit(1);
            } else {
                archiveFiles.push_back(main_path);
            }

            if (ShowYesNoBox("Extraction Complete", "ROM Extracted. Extract another?\n\n Starship supports JP and EU ROMs for voice replacement.\n Voice replacement ROM assets can also be installed in:\n Settings->Language->Install JP/EU Audio") == IDYES) {
                if(!GenAssetFile()){
                    ShowMessage("Error", "An error occured, no O2R file was generated.");
                }
            }
        } else {
            exit(1);
        }
    }
#endif

    if (std::filesystem::exists(assets_path)) {
        archiveFiles.push_back(assets_path);
    }

    if (const std::string patches_path = Ship::Context::GetPathRelativeToAppDirectory("mods");
        !patches_path.empty()) {
        if (!std::filesystem::exists(patches_path)) {
            std::filesystem::create_directories(patches_path);
        }

        if (std::filesystem::is_directory(patches_path)) {
            for (const auto& p : std::filesystem::recursive_directory_iterator(patches_path)) {
                const auto ext = p.path().extension().string();
                if (StringHelper::IEquals(ext, ".otr") || StringHelper::IEquals(ext, ".o2r")) {
                    archiveFiles.push_back(p.path().generic_string());
                }

                if (StringHelper::IEquals(ext, ".zip")) {
                    SPDLOG_WARN("Zip files should be only used for development purposes, not for distribution");
                    archiveFiles.push_back(p.path().generic_string());
                }
            }
        }
    }

    this->context->InitConfiguration();    // without this line InitConsoleVariables fails at Config::Reload()
    this->context->InitConsoleVariables(); // without this line the controldeck constructor failes in
                                           // ShipDeviceIndexMappingManager::UpdateControllerNamesFromConfig()

#ifdef HANDHELD
    this->context->GetConfig()->SetBool("Window.Fullscreen.Enabled", true); // (without it, the system's bars stay)
    Handheld::BeforeWindow();
#endif

    auto defaultMappings = std::make_shared<Ship::ControllerDefaultMappings>(
        // KeyboardKeyToButtonMappings - use built-in LUS defaults
        std::unordered_map<CONTROLLERBUTTONS_T, std::unordered_set<Ship::KbScancode>>(),
        // KeyboardKeyToAxisDirectionMappings - use built-in LUS defaults
        std::unordered_map<Ship::StickIndex, std::vector<std::pair<Ship::Direction, Ship::KbScancode>>>(),
        // SDLButtonToButtonMappings
        std::unordered_map<CONTROLLERBUTTONS_T, std::unordered_set<SDL_GameControllerButton>>{
            { BTN_A, { SDL_CONTROLLER_BUTTON_A } },
            { BTN_B, { SDL_CONTROLLER_BUTTON_X } },
            { BTN_START, { SDL_CONTROLLER_BUTTON_START } },
            { BTN_CLEFT, { SDL_CONTROLLER_BUTTON_Y } },
            { BTN_CDOWN, { SDL_CONTROLLER_BUTTON_B } },
            { BTN_DUP, { SDL_CONTROLLER_BUTTON_DPAD_UP } },
            { BTN_DDOWN, { SDL_CONTROLLER_BUTTON_DPAD_DOWN } },
            { BTN_DLEFT, { SDL_CONTROLLER_BUTTON_DPAD_LEFT } },
            { BTN_DRIGHT, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT } },
            { BTN_R, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER } },
            { BTN_Z, { SDL_CONTROLLER_BUTTON_LEFTSHOULDER } }
        },
        // SDLButtonToAxisDirectionMappings - use built-in LUS defaults
        std::unordered_map<Ship::StickIndex, std::vector<std::pair<Ship::Direction, SDL_GameControllerButton>>>(),
        // SDLAxisDirectionToButtonMappings
        std::unordered_map<CONTROLLERBUTTONS_T, std::vector<std::pair<SDL_GameControllerAxis, int32_t>>>{
            { BTN_CLEFT, { { SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1 } } },
            { BTN_CDOWN, { { SDL_CONTROLLER_AXIS_TRIGGERLEFT, 1 } } },
            { BTN_CUP, { { SDL_CONTROLLER_AXIS_RIGHTY, -1 } } },
            { BTN_CRIGHT, { { SDL_CONTROLLER_AXIS_RIGHTX, 1 } } }
        },
        // SDLAxisDirectionToAxisDirectionMappings - use built-in LUS defaults
        std::unordered_map<Ship::StickIndex, std::vector<std::pair<Ship::Direction, std::pair<SDL_GameControllerAxis, int32_t>>>>()
    );
    auto controlDeck = std::make_shared<LUS::ControlDeck>(std::vector<CONTROLLERBUTTONS_T>(), defaultMappings);

    this->context->InitResourceManager(archiveFiles, {}, 3); // without this line InitWindow fails in Gui::Init()
    this->context->InitConsole(); // without this line the GuiWindow constructor fails in ConsoleWindow::InitElement()

    auto window = std::make_shared<Fast::Fast3dWindow>(std::vector<std::shared_ptr<Ship::GuiWindow>>({}));

    auto audioChannelsSetting = Ship::Context::GetInstance()->GetConfig()->GetCurrentAudioChannelsSetting();
#ifdef VR_STANDALONE
    // @quest: the headset's processor is less even; more sound waiting to be played keeps it from crackling (Starship-VR)
    const int32_t desiredBuffered = 2400;
    // The headset has two channels, and its menu no choice (a PC's settings file may ask for 5.1)
    audioChannelsSetting = AudioChannelsSetting::audioStereo;
#elif defined(HANDHELD)
    const int32_t desiredBuffered = 2400; // @mobile: (as in the headset)
    audioChannelsSetting = AudioChannelsSetting::audioStereo;
#else
    const int32_t desiredBuffered = 1680;
#endif
    this->context->Init(archiveFiles, {}, 3, { 32000, 1024, desiredBuffered, audioChannelsSetting }, window,
                        controlDeck);

#ifndef __SWITCH__
    Ship::Context::GetInstance()->GetLogger()->set_level(
        (spdlog::level::level_enum) CVarGetInteger("gDeveloperTools.LogLevel", 1));
    Ship::Context::GetInstance()->GetLogger()->set_pattern("[%H:%M:%S.%e] [%s:%#] [%l] %v");
#endif

    auto loader = context->GetResourceManager()->GetResourceLoader();
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryAnimV0>(), RESOURCE_FORMAT_BINARY,
                                    "Animation", static_cast<uint32_t>(SF64::ResourceType::AnimData), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinarySkeletonV0>(), RESOURCE_FORMAT_BINARY,
                                    "Skeleton", static_cast<uint32_t>(SF64::ResourceType::Skeleton), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryLimbV0>(), RESOURCE_FORMAT_BINARY,
                                    "Limb", static_cast<uint32_t>(SF64::ResourceType::Limb), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryMessageV0>(), RESOURCE_FORMAT_BINARY,
                                    "Message", static_cast<uint32_t>(SF64::ResourceType::Message), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryMessageLookupV0>(),
                                    RESOURCE_FORMAT_BINARY, "MessageTable",
                                    static_cast<uint32_t>(SF64::ResourceType::MessageTable), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryEnvSettingsV0>(),
                                    RESOURCE_FORMAT_BINARY, "EnvSettings",
                                    static_cast<uint32_t>(SF64::ResourceType::Environment), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryObjectInitV0>(), RESOURCE_FORMAT_BINARY,
                                    "ObjectInit", static_cast<uint32_t>(SF64::ResourceType::ObjectInit), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryHitboxV0>(), RESOURCE_FORMAT_BINARY,
                                    "Hitbox", static_cast<uint32_t>(SF64::ResourceType::Hitbox), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryScriptV0>(), RESOURCE_FORMAT_BINARY,
                                    "Script", static_cast<uint32_t>(SF64::ResourceType::Script), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryScriptCMDV0>(), RESOURCE_FORMAT_BINARY,
                                    "ScriptCMD", static_cast<uint32_t>(SF64::ResourceType::ScriptCmd), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryColPolyV0>(), RESOURCE_FORMAT_BINARY,
                                    "ColPoly", static_cast<uint32_t>(SF64::ResourceType::ColPoly), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryVec3fV0>(), RESOURCE_FORMAT_BINARY,
                                    "Vec3f", static_cast<uint32_t>(SF64::ResourceType::Vec3f), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryVec3sV0>(), RESOURCE_FORMAT_BINARY,
                                    "Vec3s", static_cast<uint32_t>(SF64::ResourceType::Vec3s), 0);
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryGenericArrayV0>(),
                                    RESOURCE_FORMAT_BINARY, "GenericArray",
                                    static_cast<uint32_t>(SF64::ResourceType::GenericArray), 0);
    loader->RegisterResourceFactory(std::make_shared<Fast::ResourceFactoryBinaryTextureV0>(), RESOURCE_FORMAT_BINARY,
                                    "Texture", static_cast<uint32_t>(Fast::ResourceType::Texture), 0);
    loader->RegisterResourceFactory(std::make_shared<Fast::ResourceFactoryBinaryTextureV1>(), RESOURCE_FORMAT_BINARY,
                                    "Texture", static_cast<uint32_t>(Fast::ResourceType::Texture), 1);

    loader->RegisterResourceFactory(std::make_shared<Fast::ResourceFactoryBinaryVertexV0>(), RESOURCE_FORMAT_BINARY,
                                    "Vertex", static_cast<uint32_t>(Fast::ResourceType::Vertex), 0);
    loader->RegisterResourceFactory(std::make_shared<Fast::ResourceFactoryXMLVertexV0>(), RESOURCE_FORMAT_XML, "Vertex",
                                    static_cast<uint32_t>(Fast::ResourceType::Vertex), 0);

    loader->RegisterResourceFactory(std::make_shared<Fast::ResourceFactoryBinaryDisplayListV0>(),
                                    RESOURCE_FORMAT_BINARY, "DisplayList",
                                    static_cast<uint32_t>(Fast::ResourceType::DisplayList), 0);
    loader->RegisterResourceFactory(std::make_shared<Fast::ResourceFactoryXMLDisplayListV0>(), RESOURCE_FORMAT_XML,
                                    "DisplayList", static_cast<uint32_t>(Fast::ResourceType::DisplayList), 0);

    loader->RegisterResourceFactory(std::make_shared<Fast::ResourceFactoryBinaryMatrixV0>(), RESOURCE_FORMAT_BINARY,
                                    "Matrix", static_cast<uint32_t>(Fast::ResourceType::Matrix), 0);

    loader->RegisterResourceFactory(std::make_shared<Ship::ResourceFactoryBinaryBlobV0>(), RESOURCE_FORMAT_BINARY,
                                    "Blob", static_cast<uint32_t>(Ship::ResourceType::Blob), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryAudioTableV0>(), RESOURCE_FORMAT_BINARY,
                                    "AudioTable", static_cast<uint32_t>(SF64::ResourceType::AudioTable), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryAdpcmBookV0>(), RESOURCE_FORMAT_BINARY,
                                    "AdpcmBook", static_cast<uint32_t>(SF64::ResourceType::AdpcmBook), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryDrumV0>(), RESOURCE_FORMAT_BINARY,
                                    "Drum", static_cast<uint32_t>(SF64::ResourceType::Drum), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryEnvelopeV0>(), RESOURCE_FORMAT_BINARY,
                                    "Envelope", static_cast<uint32_t>(SF64::ResourceType::Envelope), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryInstrumentV0>(), RESOURCE_FORMAT_BINARY,
                                    "Instrument", static_cast<uint32_t>(SF64::ResourceType::Instrument), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinaryAdpcmLoopV0>(), RESOURCE_FORMAT_BINARY,
                                    "AdpcmLoop", static_cast<uint32_t>(SF64::ResourceType::AdpcmLoop), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinarySampleV1>(), RESOURCE_FORMAT_BINARY,
                                    "Sample", static_cast<uint32_t>(SF64::ResourceType::Sample), 1);
    
    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryXMLSampleV0>(), RESOURCE_FORMAT_XML,
                                    "Sample", static_cast<uint32_t>(SF64::ResourceType::Sample), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryBinarySoundFontV0>(), RESOURCE_FORMAT_BINARY,
                                    "SoundFont", static_cast<uint32_t>(SF64::ResourceType::SoundFont), 0);

    loader->RegisterResourceFactory(std::make_shared<SF64::ResourceFactoryXMLSoundFontV0>(), RESOURCE_FORMAT_XML,
                                    "SoundFont", static_cast<uint32_t>(SF64::ResourceType::SoundFont), 0);

    prevAltAssets = CVarGetInteger("gEnhancements.Mods.AlternateAssets", 0);
    gEnableGammaBoost = CVarGetInteger("gGraphics.GammaMode", 0) == 0;
    context->GetResourceManager()->SetAltAssetsEnabled(prevAltAssets);
}

bool GameEngine::GenAssetFile(bool exitOnFail) {
    auto extractor = new GameExtractor();

    if (!extractor->SelectGameFromUI()) {
        ShowMessage("Error", "No ROM selected.\n\nExiting...");
        if (exitOnFail) {
            exit(1);
        } else {
            return false;
        }
    }

    auto game = extractor->ValidateChecksum();
    if (!game.has_value()) {
        ShowMessage("Unsupported ROM", "The provided ROM is not supported.\n\nCheck the readme for a list of supported versions.");
        if (exitOnFail) {
            exit(1);
        } else {
            return false;
        }
    }

    ShowMessage(("Starship - Extraction - Found " + game.value()).c_str(), "The extraction process will now begin.\n\nThis may take a few minutes.", SDL_MESSAGEBOX_INFORMATION);

    return extractor->GenerateOTR();
}

// @coop: extract from a known ROM file (see baserom.z64 above); false if it is missing or not a supported ROM
bool GameEngine::GenAssetFileFromPath(const std::string& romPath) {
    auto extractor = new GameExtractor();

    if (!extractor->SelectGameFromPath(romPath)) {
        return false;
    }
    auto game = extractor->ValidateChecksum();
    if (!game.has_value()) {
        ShowMessage("Unsupported ROM",
                    "The ROM copied in by the installer (baserom.z64) is not a supported Star Fox 64 ROM.\n\n"
                    "You can pick another one next.");
        return false;
    }
    ShowMessage(("Starship - Extraction - Found " + game.value()).c_str(),
                "First launch: the game data will now be extracted from your ROM.\n\nThis may take a few minutes.",
                SDL_MESSAGEBOX_INFORMATION);
    return extractor->GenerateOTR();
}

#if defined(VR_STANDALONE) || defined(HANDHELD)
// @quest: whether the game data is there and can be read. (Voice packs in mods/ have a game version too, but only sound)
bool GameEngine::HasGameData() {
    const auto archives = Ship::Context::GetInstance()->GetResourceManager()->GetArchiveManager()->GetArchives();
    for (const auto& archive : *archives) {
        if (archive->HasGameVersion() && (std::filesystem::path(archive->GetPath()).filename() == "sf64.o2r")) {
            return true;
        }
    }
    return false;
}
#endif

#ifdef VR_STANDALONE
// @quest: without the game data the game can't start. Says so in the headset, until the player quits
static void VR_ShowGameDataNote() {
    auto wnd = std::dynamic_pointer_cast<Fast::Fast3dWindow>(Ship::Context::GetInstance()->GetWindow());
    const std::string file = Ship::Context::GetPathRelativeToAppDirectory("sf64.o2r");
    SPDLOG_ERROR("No game data that can be used: {}", file);
    GameUI::SetupGameDataNote(std::filesystem::exists(file));
    if (VR::Init(nullptr, nullptr)) {
        static Gfx sNothing[1];
        sNothing[0].words.w0 = (uintptr_t) G_ENDDL << 24;
        sNothing[0].words.w1 = 0;
        while (wnd->IsRunning()) {
            wnd->HandleEvents();
            VR::OpenMenu();
            wnd->SetRendererUCode(UcodeHandlers::ucode_f3dex); // the command set that G_ENDDL is from
            VR::RenderFrame(GameEngine_GetInterpreter(), sNothing, {});
        }
        VR::Shutdown();
    }
    wnd->Close(); // (without OpenXR nobody could see the note)
    Ship::Context::GetInstance()->GetLogger()->flush();
}
#endif

void GameEngine::Create() {
    const auto instance = Instance = new GameEngine();
#ifdef VR_STANDALONE
    if (!HasGameData()) {
        VR_ShowGameDataNote();
        return; // (and the program ends: Game.cpp)
    }
#elif defined(HANDHELD)
    if (!HasGameData()) {
        // @mobile: the app makes sure that the file is there, but it can be damaged. Without it, the next start asks for the ROM
        ShowMessage("The game data can't be read", "Start the game again and choose your ROM once more.");
        std::error_code ignored;
        std::filesystem::remove(Ship::Context::GetPathRelativeToAppDirectory("sf64.o2r"), ignored);
        return;
    }
#endif
    instance->AudioInit();
    DisplayListPatch::Run();
    GameUI::SetupGuiElements();
#if defined(__SWITCH__) || defined(__WIIU__)
    CVarRegisterInteger("gControlNav", 1); // always enable controller nav on switch/wii u
    osSetTime(0);
#endif
    PortEnhancements_Init();
    CoopUpdate_StartCheck(false); // @coop: offer newer releases from GitHub
#ifdef HANDHELD
    Handheld::AfterWindow();
#else
    VR_StartIfAsked();
#endif
}

// @vrcoop: which program answers when the game asks OpenXR for a headset
enum class VrRuntime { None, SteamVR, Other };
static VrRuntime VR_FindRuntime() {
#ifdef _WIN32
    // Where the OpenXR loader looks: an environment variable first, then the registry
    wchar_t path[1024];
    const DWORD length = GetEnvironmentVariableW(L"XR_RUNTIME_JSON", path, (DWORD) std::size(path));
    if ((length == 0) || (length >= std::size(path))) {
        DWORD size = sizeof(path);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime", RRF_RT_REG_SZ, nullptr,
                         path, &size) != ERROR_SUCCESS) {
            return VrRuntime::None;
        }
    }
    // (SteamVR's is ...\SteamVR\steamxr_win64.json)
    std::wstring name = path;
    std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) { return (wchar_t) towlower(c); });
    return (name.find(L"steamxr") != std::wstring::npos) ? VrRuntime::SteamVR : VrRuntime::Other;
#else
    return VrRuntime::None;
#endif
}

// @vrcoop: is SteamVR running? (Asking OpenXR for a headset starts SteamVR when it's the OpenXR runtime, so then Auto
// only asks when it's already up.)
static bool VR_SteamVRRunning() {
#ifdef _WIN32
    bool found = false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return false;
    }
    PROCESSENTRY32W pe = { sizeof(pe) };
    for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe)) {
        found = (_wcsicmp(pe.szExeFile, L"vrserver.exe") == 0) || (_wcsicmp(pe.szExeFile, L"vrmonitor.exe") == 0);
    }
    CloseHandle(snap);
    return found;
#else
    return false;
#endif
}

// @vrcoop: the headset (Starship-VR's way). "VR" setting gVR.Mode: 0 Auto (when a headset is ready, such as a Quest over
// Link; with SteamVR only when that's already running), 1 Always (starts SteamVR if needed), 2 Never. --vr starts it
// whatever the setting, --novr keeps the game on the monitor. It needs the Direct3D 11 renderer; otherwise, or without a
// headset, the game stays on the monitor.
void GameEngine::VR_StartIfAsked() {
#ifdef VR_STANDALONE
    // @quest: settings that the headset's menu doesn't have, but a PC's settings file may: one player, no co-op cheats,
    // nothing that needs the L button or a D-pad (the headset's controllers have neither), and the post effects' main
    // switch on (OpenGL ES has the lights only, and those have a switch of their own)
    CVarSetInteger("gCoopSplitscreen", 0);
    CVarSetInteger("gCoopGodMode", 0);
    CVarSetInteger("gLtoCharge", 0);
    CVarSetInteger("gSpawnerMod", 0);
    CVarSetInteger("gDebugSpeedControl", 0);
    CVarSetInteger("gPostFx", 1);
    // The headset runs the game itself: there is nothing to ask or to find
    if (getenv("STARSHIP_COOP_TEST_FLAT") != nullptr) {
        return; // (a test on an ordinary Android device or the emulator: the test pilots fly, and it shows on its screen)
    }
    if (!VR::Init(nullptr, nullptr)) {
        SPDLOG_ERROR("OpenXR didn't start: closing the game, nobody could see it");
        Ship::Context::GetInstance()->GetWindow()->Close();
    }
    return;
#endif
    int mode = CVarGetInteger("gVR.Mode", 0);
    if (CVarGetInteger("gVR.Enabled", 0) != 0) {
        mode = 1;
    }
#ifdef _WIN32
    for (int i = 1; i < __argc; i++) {
        if (strcmp(__argv[i], "--vr") == 0) {
            mode = 1;
        } else if (strcmp(__argv[i], "--novr") == 0) {
            mode = 2;
        }
    }
#endif
    if (mode == 2) {
        return;
    }
    if (mode == 0) {
        const VrRuntime runtime = VR_FindRuntime();
        if (runtime == VrRuntime::None) {
            SPDLOG_INFO("VR: this PC has no OpenXR runtime, so the game starts on the monitor (VR setting: Auto)");
            return;
        }
        if ((runtime == VrRuntime::SteamVR) && !VR_SteamVRRunning()) {
            SPDLOG_INFO("VR: SteamVR isn't running, so the game starts on the monitor (VR setting: Auto)");
            return;
        }
    }
    auto interpreter = GameEngine_GetInterpreter();
    auto rapi = (interpreter != nullptr) ? interpreter->GetCurrentRenderingAPI() : nullptr;
    if ((rapi == nullptr) || (rapi->GetNativeDevice() == nullptr)) {
        SPDLOG_WARN("VR needs the Direct3D 11 renderer (Settings > Graphics > Renderer); staying on the monitor");
        return;
    }
    if (!VR::Init(rapi->GetNativeDevice(), rapi->GetNativeContext())) {
        SPDLOG_WARN("No VR headset found; staying on the monitor");
    }
}

void GameEngine::Destroy() {
    VR::Shutdown();
    PortEnhancements_Exit();
    AudioExit();
    for (auto ptr : MemoryPool) {
        free(ptr);
    }
    MemoryPool.clear();
#ifdef __SWITCH__
    Ship::Switch::Exit();
#endif
#if defined(VR_STANDALONE) || defined(HANDHELD)
    // @quest: the app's process ends right after this (GameActivity.java), and a thread of its own writes the log
    Ship::Context::GetInstance()->GetLogger()->flush();
#endif
}

void GameEngine::StartFrame() const {
    using Ship::KbScancode;
    const int32_t dwScancode = this->context->GetWindow()->GetLastScancode();
    this->context->GetWindow()->SetLastScancode(-1);

    switch (dwScancode) {
        case KbScancode::LUS_KB_TAB: {
            // Toggle HD Assets
            CVarSetInteger("gEnhancements.Mods.AlternateAssets", !CVarGetInteger("gEnhancements.Mods.AlternateAssets", 0));
            break;
        }
        case KbScancode::LUS_KB_F4: {
            if (!CoopNet_IsOn()) { // (@lan: the others' games would go on)
                gNextGameState = GSTATE_BOOT;
            }
            break;
        }
        default:
            break;
    }
}

#if 0
// Values for 44100 hz
#define SAMPLES_HIGH 752
#define SAMPLES_LOW 720
#else
// Values for 32000 hz
#define SAMPLES_HIGH 560
#define SAMPLES_LOW 528

#endif

#define MAX_NUM_AUDIO_CHANNELS 6

extern "C" u16 audBuffer = 0;
#include <sf64audio_provisional.h>

extern "C" volatile s32 gAudioTaskCountQ;
int frames = 0;
extern "C" int countermin = 0;

extern "C" unsigned short samples_high = SAMPLES_HIGH;
extern "C" unsigned short samples_low = SAMPLES_LOW;

void GameEngine::HandleAudioThread() {
#ifdef PIPE_DEBUG
    std::ofstream outfile("audio.bin", std::ios::binary | std::ios::app);
#endif
    while (audio.running) {
        {
            std::unique_lock<std::mutex> Lock(audio.mutex);
            while (!audio.processing && audio.running) {
                audio.cv_to_thread.wait(Lock);
            }
            if (!audio.running) {
                break;
            }
        }

        // gVIsPerFrame = 2;

#define AUDIO_FRAMES_PER_UPDATE (gVIsPerFrame > 0 ? gVIsPerFrame : 1)
#define MAX_AUDIO_FRAMES_PER_UPDATE 5 // Compile-time constant with max value of gVIsPerFrame

        std::unique_lock<std::mutex> Lock(audio.mutex);
        int samples_left = AudioPlayerBuffered();
        u32 num_audio_samples = samples_left < AudioPlayerGetDesiredBuffered() ? (((samples_high))) : (((samples_low)));

        frames++;

        if (frames > 60) {
            countermin++;
        }

        const int32_t num_audio_channels = GetNumAudioChannels();

        s16 audio_buffer[SAMPLES_HIGH * MAX_NUM_AUDIO_CHANNELS * MAX_AUDIO_FRAMES_PER_UPDATE] = { 0 };
        for (int i = 0; i < AUDIO_FRAMES_PER_UPDATE; i++) {
            AudioThread_CreateNextAudioBuffer(audio_buffer + i * (num_audio_samples * num_audio_channels),
                                              num_audio_samples);
        }
#ifdef PIPE_DEBUG
        if (outfile.is_open()) {
            outfile.write(reinterpret_cast<char*>(audio_buffer),
                          num_audio_samples * (sizeof(int16_t) * num_audio_channels * AUDIO_FRAMES_PER_UPDATE));
        }
#endif
        AudioPlayerPlayFrame((u8*) audio_buffer,
                             num_audio_samples * (sizeof(int16_t) * num_audio_channels * AUDIO_FRAMES_PER_UPDATE));
#ifdef VR_STANDALONE
        VR::GameSound(audio_buffer, num_audio_samples * AUDIO_FRAMES_PER_UPDATE, num_audio_channels); // @ar
#endif
        
        audio.processing = false;
        audio.cv_from_thread.notify_one();
    }
#ifdef PIPE_DEBUG
    outfile.close();
#endif
}

void GameEngine::StartAudioFrame() {
    {
        std::unique_lock<std::mutex> Lock(audio.mutex);
        audio.processing = true;
    }
    audio.cv_to_thread.notify_one();
}

void GameEngine::EndAudioFrame() {
    {
        std::unique_lock<std::mutex> Lock(audio.mutex);
        while (audio.processing) {
            audio.cv_from_thread.wait(Lock);
        }
    }
}

void GameEngine::AudioInit() {
    if (!audio.running) {
        audio.running = true;
        audio.thread = std::thread(HandleAudioThread);
    }
}

void GameEngine::AudioExit() {
    {
        std::unique_lock lock(audio.mutex);
        audio.running = false;
    }
    audio.cv_to_thread.notify_all();
    // Wait until the audio thread quit
    audio.thread.join();
}

// @vrcoop: frames really shown on the monitor (for the automatic resolution)
static int sMonitorFrames = 0;
static int sHeadsetFrames = 0;    // (VR: frames shown in the headset)
static bool sHeadsetAway = false; // (VR: the headset didn't show some: it isn't ready, or not on anyone's head)

// The menu's "Enable Alternative Assets", as soon as it's changed
static void ApplyAltAssets() {
    bool curAltAssets = CVarGetInteger("gEnhancements.Mods.AlternateAssets", 0);
    if (prevAltAssets != curAltAssets) {
        prevAltAssets = curAltAssets;
        Ship::Context::GetInstance()->GetResourceManager()->SetAltAssetsEnabled(curAltAssets);
        gfx_texture_cache_clear();
    }
}

void GameEngine::RunCommands(Gfx* Commands, const std::vector<std::unordered_map<Mtx*, MtxF>>& mtx_replacements,
                             bool again) {
    auto wnd = std::dynamic_pointer_cast<Fast::Fast3dWindow>(Ship::Context::GetInstance()->GetWindow());

    if (wnd == nullptr) {
        return;
    }

    auto interpreter = wnd->GetInterpreterWeak().lock().get();

    // Process window events for resize, mouse, keyboard events
    wnd->HandleEvents();

    // (which of a step's pictures it is: the ground's pattern, for example, has a place of its own in each of them. The last one
    // left the number of the next)
    interpreter->mInterpolationIndex = again ? (std::max)(0, interpreter->mInterpolationIndex - 1) : 0;

    for (const auto& m : mtx_replacements) {
#ifdef HANDHELD
        // @mobile: AR: the game stands on the player's table
        const bool drawn = ArTable::Pass(*wnd) ? ArTable::Draw(*wnd, Commands, m) : wnd->DrawAndRunGraphicsCommands(Commands, m);
#else
        const bool drawn = wnd->DrawAndRunGraphicsCommands(Commands, m);
#endif
        if (drawn) {
            sMonitorFrames++;
        }
        interpreter->mInterpolationIndex++;
    }

    ApplyAltAssets();
}

// @vrcoop: the monitor's list while a headset is in use (the other co-op players), set by the game each frame; null:
// the monitor shows the headset's left eye
extern "C" Gfx* gVrMonitorDisp;
Gfx* gVrMonitorDisp = nullptr;
#if defined(_WIN32) && !defined(VR_STANDALONE)
extern "C" bool gLusPresentImmediately; // (Direct3D's: gfx_dxgi.cpp)
#endif

// In VR the headset's refresh rate paces rendering. Game ticks are scheduled by the clock instead of by a fixed number
// of rendered frames, so the game (and the audio it produces each tick) keeps its native rate even when the headset
// drops a frame. (Starship-VR's RunVRFrames)
static void RunVRMonitor(Fast::Fast3dWindow* wnd, const std::unordered_map<Mtx*, MtxF>& mtxReplacements);
extern "C" double CoopNet_SlowDown(void);
static void RunVRFrames(Fast::Fast3dWindow* wnd, Gfx* commands) {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point sTickStart = Clock::now();
    // (@lan: a copy of the game that is a little ahead of the others takes a little longer)
    const auto tickDuration = std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(gVIsPerFrame / 60.0 + CoopNet_SlowDown() / 1000.0));
    const auto frameDuration =
        std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / VR::GetRefreshRate()));
    auto interpreter = wnd->GetInterpreterWeak().lock().get();

    // @lan: while the game waits for the others, the headset shows the end of the last step, picture by picture. Afterwards
    // the next step takes its whole time
    static bool sWaited = false;
    if (CoopNet_IsHolding()) {
        sWaited = true;
        interpreter->mInterpolationIndex = (std::max)(1, (int)GameEngine::GetInterpolationFrameCount()) - 1;
        VR::RenderFrame(interpreter, commands, {});
        // (the monitor goes on as well, with its menu and the notes)
        static Clock::time_point sLastHeld;
        if (Clock::now() - sLastHeld > std::chrono::milliseconds(30)) {
            sLastHeld = Clock::now();
            RunVRMonitor(wnd, {});
        }
        return;
    }
    if (sWaited || (Clock::now() - sTickStart > tickDuration * 4)) {
        // Far behind (loading, the headset paused): resynchronize instead of rushing through ticks
        sTickStart = Clock::now();
        sWaited = false;
    }
    const auto tickEnd = sTickStart + tickDuration;

    // @vrcoop: the monitor gets frame smoothing too, at the frame smoothing rate (but never more often than the headset)
    static Clock::time_point sLastMonitor = Clock::now();
    const auto monitorDuration = std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(1.0 / (std::max)(30u, GameEngine::Instance->GetInterpolationFPS())));
    bool monitorDrawn = false;
    bool first = true;

    const int parts = (int)GameEngine::GetInterpolationFrameCount();
    do {
        VR::TimePart(VR::Part::Step);
        // Show the state at the time this frame reaches the display, between the previous tick and this one
        const double step = std::chrono::duration<double>(Clock::now() + frameDuration - sTickStart) / tickDuration;
        std::unordered_map<Mtx*, MtxF> replacements;
        if (!(step >= 1.0 || GfxDebuggerIsDebugging())) {
            replacements = FrameInterpolation_Interpolate((float) step);
        }
        // (and the patterns that move, as the ground's, at the same time)
        const int part = (std::clamp)((int)std::lround(step * parts) - 1, 0, parts - 1);
        interpreter->mInterpolationIndex = part;
        VR::TimePart(VR::Part::Between);
        if (VR::RenderFrame(interpreter, commands, replacements)) {
            sHeadsetFrames++;
        } else {
            sHeadsetAway = true;
        }
        if (first) { // @ar: (the live view shows the end of the step)
            interpreter->mInterpolationIndex = parts - 1;
            VR::DrawLive(interpreter, commands, FrameInterpolation_OtherCamera(), tickEnd);
            interpreter->mInterpolationIndex = part;
            first = false;
        }
        if (Clock::now() - sLastMonitor >= monitorDuration * 0.9) {
            sLastMonitor = Clock::now();
            RunVRMonitor(wnd, replacements);
            monitorDrawn = true;
        }
    } while (Clock::now() + frameDuration / 2 < tickEnd);
    if (!monitorDrawn) {
        // (at least one monitor frame per game tick)
        sLastMonitor = Clock::now();
        interpreter->mInterpolationIndex = parts - 1;
        RunVRMonitor(wnd, {});
    }

    sTickStart = tickEnd;
}

// The monitor while the headset is in use: the other players' list, or the middle of the headset's left eye
static void RunVRMonitor(Fast::Fast3dWindow* wnd, const std::unordered_map<Mtx*, MtxF>& mtxReplacements) {
#ifdef VR_STANDALONE
    return; // @quest: there is no monitor
#endif
    auto interpreter = wnd->GetInterpreterWeak().lock().get();
    if (gVrMonitorDisp != nullptr) {
        if (wnd->DrawAndRunGraphicsCommands(gVrMonitorDisp, mtxReplacements)) {
            sMonitorFrames++;
        }
        return;
    }
    static Gfx sNothing[1];
    sNothing[0].words.w0 = (uintptr_t)G_ENDDL << 24;
    sNothing[0].words.w1 = 0;
    if (!wnd->IsFrameReady()) {
        return;
    }
    sMonitorFrames++;
    auto gui = wnd->GetGui();
    gui->StartDraw();
    interpreter->StartFrame();
    interpreter->Run(sNothing, {});
    int w = 0, h = 0;
    interpreter->mGfxFrameBuffer = (uintptr_t)VR::GetMirrorTexture(&w, &h);
    gui->EndDraw();
    interpreter->EndFrame();
}

// @vrcoop: "Auto resolution" (gAutoResolution, on by default). When the monitor shows fewer than 60 frames a second,
// its resolution goes down a little at a time (starting from the Internal Resolution setting, which is left as it is)
// until it's back at 60. If it isn't meant to show 60 (frame smoothing set to less, or a slower monitor), what it is
// meant to show counts instead.
// With a headset, only the headset's frames count, and how many it wants. The monitor gets a frame after every second
// or third of them (36 a second at 72 Hz, 45 at 90 Hz, see RunVRFrames), so it never gets to 60 there, however fast the
// PC is. The headset keeps its resolution unless the monitor would have to go below 720p.
extern "C" float gLusAutoResolutionScale;
static void AutoResolution_Update(Fast::Fast3dWindow* wnd) {
    using Clock = std::chrono::steady_clock;
    constexpr double kWindow = 2.0;   // seconds per measurement
    // The monitor may miss 2 frames a second (timing jitter). The headset may miss a tenth of its frames: it gets over a
    // missed one by itself, and it never gets back the resolution it lost
    constexpr double kRoomMonitor = 2.0;
    constexpr double kEnoughHeadset = 0.9;
    // (STARSHIP_COOP_AUTORES_TARGET=<fps>: the frames a second it takes, for tests)
    static const char* sTestTarget = getenv("STARSHIP_COOP_AUTORES_TARGET");
    static int sWindows = 0;
    constexpr float kStep = 0.05f;
    static Clock::time_point sStart = Clock::now();
    static Clock::time_point sLast = Clock::now();
    static double sLongestGap = 0.0;
    static bool sHadToWait = false; // @lan: for the others in a game together
    static int sSlowWindows = 0;
    static float sVrScale = 1.0f;

    const auto now = Clock::now();
    sLongestGap = (std::max)(sLongestGap, std::chrono::duration<double>(now - sLast).count());
    sLast = now;
    sHadToWait |= CoopNet_HadToWait();
    if (!CVarGetInteger("gAutoResolution", 1)) {
        if ((gLusAutoResolutionScale != 1.0f) || (sVrScale != 1.0f)) {
            gLusAutoResolutionScale = sVrScale = 1.0f;
            VR::SetAutoResolutionScale(1.0f);
            SPDLOG_INFO("Auto resolution off: back to full resolution");
        }
        sStart = now;
        sLongestGap = 0.0;
        sMonitorFrames = sHeadsetFrames = 0;
        sHeadsetAway = sHadToWait = false;
        return;
    }
    const double secs = std::chrono::duration<double>(now - sStart).count();
    if (secs < kWindow) {
        return;
    }
    const bool vr = VR::IsActive();
    const double fps = (vr ? sHeadsetFrames : sMonitorFrames) / secs;
    const double wanted = vr ? VR::GetRefreshRate()
                             : (std::clamp)(GameEngine::Instance->GetInterpolationFPS(), 30u, 60u);
    const double target = sTestTarget ? atof(sTestTarget) : (vr ? wanted * kEnoughHeadset : wanted - kRoomMonitor);
    // loading, a pause in the game, or a headset that isn't in use: not a measure of the frame rate
    const bool hitch = (sLongestGap > 0.25) || (vr && sHeadsetAway) || sHadToWait;
    if ((++sWindows % 15) == 1) {
        SPDLOG_INFO("Auto resolution: monitor {:.0f} fps at {:.0f}%{}", sMonitorFrames / secs,
                    gLusAutoResolutionScale * 100.0f,
                    vr ? fmt::format(", headset {:.0f} of {:.0f} fps at {:.0f}%", fps, wanted, sVrScale * 100.0f)
                       : fmt::format(" ({:.0f} wanted)", wanted));
    }
    sStart = now;
    sLongestGap = 0.0;
    sMonitorFrames = sHeadsetFrames = 0;
    sHeadsetAway = sHadToWait = false;
#ifdef VR_STANDALONE
    return; // @quest: only measured. What slows the headset down is its processor, and fewer pixels don't help that
#endif
    if (hitch) {
        sSlowWindows = 0;
        return;
    }
    // Two slow measurements in a row before stepping down; then wait for a fresh measurement at the new size
    sSlowWindows = (fps < target) ? (sSlowWindows + 1) : 0;
    if (sSlowWindows < 2) {
        return;
    }
    sSlowWindows = 0;

    const float userScale = CVarGetFloat("gInternalResolution", 1.0f);
    const float windowHeight = (float)(std::max)(1u, wnd->GetHeight());
    const float floor = (std::min)(1.0f, 720.0f / (windowHeight * userScale)); // no lower than 720p
    const std::string rate = fmt::format("{} at {:.0f} of {:.0f} fps", vr ? "headset" : "monitor", fps, wanted);
    if (gLusAutoResolutionScale - kStep >= floor - 0.001f) {
        gLusAutoResolutionScale -= kStep;
        SPDLOG_INFO("Auto resolution: {}, monitor resolution down to {:.0f}% ({} lines)", rate,
                    gLusAutoResolutionScale * 100.0f, (int)(windowHeight * userScale * gLusAutoResolutionScale));
    } else if (gLusAutoResolutionScale > floor + 0.001f) {
        gLusAutoResolutionScale = floor;
        SPDLOG_INFO("Auto resolution: {}, monitor resolution down to 720p", rate);
    } else if (vr && (sVrScale - kStep >= 0.5f - 0.001f)) {
        sVrScale -= kStep;
        VR::SetAutoResolutionScale(sVrScale);
        SPDLOG_INFO("Auto resolution: {} and the monitor already at 720p; headset resolution down to {:.0f}%", rate,
                    sVrScale * 100.0f);
    }
}

extern "C" bool CoopRecord_IsFast(void);

void GameEngine::ProcessGfxCommands(Gfx* commands) {
    auto wnd = std::dynamic_pointer_cast<Fast::Fast3dWindow>(Ship::Context::GetInstance()->GetWindow());

    if (wnd == nullptr) {
        return;
    }

    if(gEnableGammaBoost) {
        wnd->EnableSRGBMode();
    }
    wnd->SetRendererUCode(UcodeHandlers::ucode_f3dex);

#if defined(_WIN32) && !defined(VR_STANDALONE)
    gLusPresentImmediately = VR::IsActive();
#endif
    if (VR::IsActive()) {
#ifdef VR_STANDALONE
        // @quest: controllers that come or go are noticed by a part of the monitor's menu, which isn't drawn here. (Before
        // the window's events: it may wait here as well while the app is paused, and what happened then counts below)
        if (auto deviceHandler = wnd->GetGui()->GetGuiWindow("SDLAddRemoveDeviceEventHandler")) {
            deviceHandler->Update();
        }
#endif
        wnd->HandleEvents();
#ifdef VR_STANDALONE
        if (!wnd->IsRunning()) {
            return; // @quest: Android may have ended the app while it was paused, and taken OpenGL's context with it
        }
#endif
        RunVRFrames(wnd.get(), commands);
        ApplyAltAssets();
        VR::EndGameFrame();
        AutoResolution_Update(wnd.get());
        return;
    }

    std::vector<std::unordered_map<Mtx*, MtxF>> mtx_replacements;
    int target_fps = GameEngine::Instance->GetInterpolationFPS();
    static int last_fps;
    static int last_update_rate;
    static int time;
    int fps = target_fps;
    int original_fps = 60 / gVIsPerFrame;

    if (target_fps == 20 || original_fps > target_fps) {
        fps = original_fps;
    }

    if (last_fps != fps || last_update_rate != gVIsPerFrame) {
        time = 0;
    }

    // time_base = fps * original_fps (one second)
    int next_original_frame = fps;

    while (time + original_fps <= next_original_frame) {
        time += original_fps;
        if (time != next_original_frame) {
            mtx_replacements.push_back(FrameInterpolation_Interpolate((float) time / next_original_frame));
        } else {
            mtx_replacements.emplace_back();
        }
    }

    time -= fps;

    // @lan: a copy of the game that is a little ahead of the others takes a little longer for its pictures
    int pace = fps;
    if (const double slowDown = CoopNet_SlowDown(); slowDown > 0.0) {
        const double step = 1000.0 / original_fps;
        pace = std::clamp((int)std::lround(fps * step / (step + slowDown)), fps / 2, fps - 1);
    }

    if (wnd != nullptr) {
        // @vrcoop: test flights can run as fast as the PC can (CoopRecord.cpp)
        wnd->SetTargetFps(CoopRecord_IsFast() ? 100000 : pace);
        wnd->SetMaximumFrameLatency(CVarGetInteger("gRenderParallelization", 1) ? 2 : 1);
    }

    // When the gfx debugger is active, only run with the final mtx
    // (@lan: and while the game waits for the others: the last picture once more)
    if (GfxDebuggerIsDebugging() || CoopNet_IsHolding()) {
        mtx_replacements.clear();
        mtx_replacements.emplace_back();
    }

    RunCommands(commands, mtx_replacements, CoopNet_IsHolding());
    AutoResolution_Update(wnd.get());

    last_fps = fps;
    last_update_rate = gVIsPerFrame;
}

uint32_t GameEngine::GetInterpolationFPS() {
    if (CVarGetInteger("gMatchRefreshRate", 0)) {
        return Ship::Context::GetInstance()->GetWindow()->GetCurrentRefreshRate();

    } else if (CVarGetInteger("gVsyncEnabled", 1) ||
               !Ship::Context::GetInstance()->GetWindow()->CanDisableVerticalSync()) {
        return std::min<uint32_t>(Ship::Context::GetInstance()->GetWindow()->GetCurrentRefreshRate(),
                                  CVarGetInteger("gInterpolationFPS", 60));
    }

    return CVarGetInteger("gInterpolationFPS", 60);
}

uint32_t GameEngine::GetInterpolationFrameCount()
{
	// @vrcoop: a headset has a rate of its own. (With fewer than it shows, the ground's pattern was in the wrong place in
	// the others: at 90 pictures a second in every third one)
	const float rate = VR::IsActive() ? VR::GetRefreshRate() : (float)GetInterpolationFPS();
	return ceil(rate / (60.0f / gVIsPerFrame));
}

extern "C" uint32_t GameEngine_GetInterpolationFrameCount() {
	return GameEngine::GetInterpolationFrameCount();
}

void GameEngine::ShowMessage(const char* title, const char* message, SDL_MessageBoxFlags type) {
#if defined(__SWITCH__)
    SPDLOG_ERROR(message);
#else
    SDL_ShowSimpleMessageBox(type, title, message, nullptr);
    SPDLOG_ERROR(message);
#endif
}

int GameEngine::ShowYesNoBox(const char* title, const char* box) {
    int ret;
#ifdef _WIN32
    ret = MessageBoxA(nullptr, box, title, MB_YESNO | MB_ICONQUESTION);
#elif defined(__SWITCH__)
    SPDLOG_ERROR(box);
    return IDYES;
#else
    SDL_MessageBoxData boxData = { 0 };
    SDL_MessageBoxButtonData buttons[2] = { { 0 } };

    buttons[0].buttonid = IDYES;
    buttons[0].text = "Yes";
    buttons[0].flags = SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
    buttons[1].buttonid = IDNO;
    buttons[1].text = "No";
    buttons[1].flags = SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
    boxData.numbuttons = 2;
    boxData.flags = SDL_MESSAGEBOX_INFORMATION;
    boxData.message = box;
    boxData.title = title;
    boxData.buttons = buttons;
    SDL_ShowMessageBox(&boxData, &ret);
#endif
    return ret;
}

bool GameEngine::HasVersion(SF64Version ver){
    auto versions = Ship::Context::GetInstance()->GetResourceManager()->GetArchiveManager()->GetGameVersions();
    return std::find(versions.begin(), versions.end(), ver) != versions.end();
}

extern "C" bool GameEngine_HasVersion(SF64Version ver) {
    return GameEngine::HasVersion(ver);
}

extern "C" uint32_t GameEngine_GetSampleRate() {
    auto player = Ship::Context::GetInstance()->GetAudio()->GetAudioPlayer();
    if (player == nullptr) {
        return 0;
    }

    if (!player->IsInitialized()) {
        return 0;
    }

    return player->GetSampleRate();
}

extern "C" uint32_t GameEngine_GetSamplesPerFrame() {
    return SAMPLES_PER_FRAME;
}

// End

Fast::Interpreter* GameEngine_GetInterpreter() {
    return static_pointer_cast<Fast::Fast3dWindow>(Ship::Context::GetInstance()->GetWindow())
             ->GetInterpreterWeak()
             .lock()
             .get();
}

// @coop: while a co-op view is drawn into its own 4:3 frame, lay the HUD and backgrounds out for 4:3
extern "C" bool gCoopForce43;
extern "C" float gCoopViewAspect;
// While a co-op view is drawn, the game sees that view's aspect ratio (4:3, or the wide over-under strip)
// @vrcoop: set by the game while it builds the monitor's list in VR
extern "C" bool gVrBuildingMonitor;
bool gVrBuildingMonitor = false;
static float CoopAspect(float aspect) {
    if (!gCoopForce43) {
        // (VR: the headset's 2D sits on a 4:3 virtual screen)
        return (VR::IsActive() && !gVrBuildingMonitor) ? (4.0f / 3.0f) : aspect;
    }
    return (gCoopViewAspect > 0.0f) ? gCoopViewAspect : (4.0f / 3.0f);
}

// @coop: by default every gamepad drives port 1 and ports 2-4 ignore all gamepads. With split-screen co-op on, the
// gamepads are split by controller number (Steam Input's controller 1, 2...): every device numbered like the first
// controller drives Player 1, every device numbered like the second drives Player 2, and so on up to Player 4. Matching by number, not by single
// device, matters under Steam Input: Windows can list each pad twice (the real pad, which Steam silences, and Steam's
// virtual pad), and both copies must go to the same player.
extern "C" s32 gCamCount;
extern "C" bool gCoopMode;

extern "C" void Coop_AssignGamepads(bool coop) {
    static std::string sLastLog;
    static std::string sLastSignature;
    static CoopPadMemory sMemory;
    static bool sCoopHasPads = false;
    // Which ports ignored each gamepad before co-op took it over
    static std::unordered_map<int32_t, std::array<bool, 4>> sBeforeCoop;
    auto deck = Ship::Context::GetInstance()->GetControlDeck();
    if (deck == nullptr) {
        return;
    }
    auto manager = deck->GetConnectedPhysicalDeviceManager();
    if (manager == nullptr) {
        return;
    }

    // Players 2-4 get the standard gamepad buttons if their slot has never been set up (only Player 1's slot gets
    // defaults otherwise, so Players 3 and 4 had no controls at all). The keyboard stays with Player 1.
    static bool sDefaultsChecked = false;
    if (!sDefaultsChecked) {
        sDefaultsChecked = true;
        for (uint8_t port = 1; port < 4; port++) {
            auto controller = deck->GetControllerByPort(port);
            if (controller != nullptr && !controller->HasConfig()) {
                controller->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
                SPDLOG_INFO("Co-op: gave Player {} the default gamepad buttons", port + 1);
            }
        }
    }

    // Without co-op, the gamepads stay as they are: a new one drives Player 1, and in Versus mode the other players get
    // theirs in the controller settings
    if (!coop) {
        // (a gamepad that doesn't work: the log tells whether the game knows of it)
        static std::unordered_map<int32_t, std::string> sKnown;
        if (auto names = manager->GetConnectedSDLGamepadNames(); names != sKnown) {
            sKnown = std::move(names);
            std::string list;
            for (auto& [id, name] : sKnown) {
                SDL_GameController* pad = SDL_GameControllerFromInstanceID(id);
                const char* path = (pad != nullptr) ? SDL_GameControllerPath(pad) : nullptr;
                list += " [" + std::to_string(id) + " \"" + name + "\", " + ((path != nullptr) ? path : "?") + "]";
            }
            SPDLOG_INFO("Gamepads:{}", sKnown.empty() ? " none" : list);
        }
        if (sCoopHasPads) {
            // Co-op was just switched off: put back what it changed
            for (auto& [id, ignored] : sBeforeCoop) {
                for (uint8_t port = 0; port < ignored.size(); port++) {
                    if (ignored[port]) {
                        manager->IgnoreInstanceIdForPort(port, id);
                    } else {
                        manager->UnignoreInstanceIdForPort(port, id);
                    }
                }
            }
            sBeforeCoop.clear();
            sLastLog.clear();
            sLastSignature.clear();
            sMemory = {};
            sCoopHasPads = false;
            SPDLOG_INFO("Co-op gamepads: off, back to the setup from before co-op");
        }
        return;
    }
    sCoopHasPads = true;

    // During a co-op level the number of players is the one the level started with (the setting only applies from
    // the next level, so changing it mid-mission must not take controllers away from players still in the level)
    int players = 1;
    if (coop) {
        players = (gCoopMode && (gCamCount >= 2)) ? std::min<int>(gCamCount, 4)
                                                  : std::clamp(CVarGetInteger("gCoopPlayers", 2), 2, 4);
    }

    auto names = manager->GetConnectedSDLGamepadNames();
    std::vector<CoopPad> pads;
    std::string signature = std::to_string(coop) + "/" + std::to_string(players) + "/" + std::to_string(gCoopMode);
    for (auto& [id, name] : names) {
        SDL_GameController* pad = SDL_GameControllerFromInstanceID(id);
        int playerIndex = (pad != nullptr) ? SDL_GameControllerGetPlayerIndex(pad) : -1;
        pads.push_back({ id, playerIndex });
        signature += " " + std::to_string(id) + "#" + std::to_string(playerIndex);
    }
    // Nothing changed since the last frame: keep the assignment as it is
    if (signature == sLastSignature) {
        return;
    }
    sLastSignature = signature;

    // @vrcoop: the headset's controllers are Player 1; the gamepads are shared out among the other players
    const int32_t vrPad = VR::VirtualGamepadId();
    const bool vrPadOn = (vrPad >= 0) && std::any_of(pads.begin(), pads.end(), [vrPad](auto& p) { return p.id == vrPad; });
    if (vrPadOn) {
        pads.erase(std::remove_if(pads.begin(), pads.end(), [vrPad](auto& p) { return p.id == vrPad; }), pads.end());
    }

    // Players keep their controllers during a co-op level (see CoopGamepads.h)
    bool sticky = coop && gCoopMode;
    auto owner = (vrPadOn && coop) ? CoopPlanGamepads(pads, coop, (std::max)(1, players - 1), sticky, sMemory)
                                   : CoopPlanGamepads(pads, coop, players, sticky, sMemory);
    if (vrPadOn) {
        if (coop) {
            for (auto& o : owner) {
                o.second = (std::min)(o.second + 1, 3);
            }
        }
        owner.push_back({ vrPad, 0 });
    }

    for (auto& [id, player] : owner) {
        if (!sBeforeCoop.contains(id)) {
            auto& ignored = sBeforeCoop[id];
            for (uint8_t port = 0; port < ignored.size(); port++) {
                ignored[port] = manager->PortIsIgnoringInstanceId(port, id);
            }
        }
        for (int port = 0; port < 4; port++) {
            if (port == player) {
                manager->UnignoreInstanceIdForPort(port, id);
            } else {
                manager->IgnoreInstanceIdForPort(port, id);
            }
        }
    }

    std::string log = "Co-op gamepads:";
    for (auto& [id, name] : names) {
        SDL_GameController* pad = SDL_GameControllerFromInstanceID(id);
        log += " [" + std::to_string(id) + " \"" + name + "\" #" +
               std::to_string((pad != nullptr) ? SDL_GameControllerGetPlayerIndex(pad) : -1) + "]";
    }
    log += " ->";
    for (auto& [id, player] : owner) {
        log += " " + std::to_string(id) + ":P" + std::to_string(player + 1);
    }
    if (log != sLastLog) {
        sLastLog = log;
        SPDLOG_INFO("{}", log);
    }
}

// @vrcoop test (CoopTest.c, STARSHIP_COOP_FAKEPADS=<1-3>): plugs in that many virtual gamepads, which take turns
// pushing their stick in their own direction (pad 1 right, pad 2 up, pad 3 left), so the pad log shows which player
// each one drives
extern "C" void CoopTest_FakePads(int count, unsigned frame) {
    static std::vector<SDL_Joystick*> sPads;
    static const char* sNames[3] = { "Coop Test Pad 1", "Coop Test Pad 2", "Coop Test Pad 3" };
    count = (std::clamp)(count, 0, 3);
    while ((int)sPads.size() < count) {
        SDL_VirtualJoystickDesc desc = {};
        desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        desc.naxes = SDL_CONTROLLER_AXIS_MAX;
        desc.nbuttons = SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1;
        desc.button_mask = (1u << (SDL_CONTROLLER_BUTTON_DPAD_RIGHT + 1)) - 1;
        desc.axis_mask = (1u << SDL_CONTROLLER_AXIS_MAX) - 1;
        desc.name = sNames[sPads.size()];
        int id = SDL_JoystickAttachVirtualEx(&desc);
        SDL_Joystick* joy = nullptr;
        for (int i = 0; (id >= 0) && (i < SDL_NumJoysticks()); i++) {
            if (SDL_JoystickGetDeviceInstanceID(i) == id) {
                joy = SDL_JoystickOpen(i);
            }
        }
        if (joy == nullptr) {
            SPDLOG_ERROR("[cooptest] could not add a test pad: {}", SDL_GetError());
            return;
        }
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) {
            const bool trigger = (a == SDL_CONTROLLER_AXIS_TRIGGERLEFT) || (a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
            SDL_JoystickSetVirtualAxis(joy, a, trigger ? SDL_JOYSTICK_AXIS_MIN : 0);
        }
        SPDLOG_INFO("[cooptest] test pad {} plugged in (id {})", sPads.size() + 1, SDL_JoystickInstanceID(joy));
        sPads.push_back(joy);
    }
    // One pad at a time, for half a second each
    const int active = (int)((frame / 15) % (unsigned)(count * 2));
    for (int k = 0; k < (int)sPads.size(); k++) {
        const bool on = (active == k * 2);
        SDL_JoystickSetVirtualAxis(sPads[k], SDL_CONTROLLER_AXIS_LEFTX,
                                   !on ? 0 : ((k == 0) ? SDL_JOYSTICK_AXIS_MAX : ((k == 2) ? SDL_JOYSTICK_AXIS_MIN : 0)));
        SDL_JoystickSetVirtualAxis(sPads[k], SDL_CONTROLLER_AXIS_LEFTY, (on && (k == 1)) ? SDL_JOYSTICK_AXIS_MIN : 0);
    }
}

extern "C" float GameEngine_GetAspectRatio() {
    auto interpreter = GameEngine_GetInterpreter();
    return CoopAspect(interpreter->mCurDimensions.aspect_ratio);
}

extern "C" uint32_t GameEngine_GetGameVersion() {
    return 0x00000001;
}

static const char* sOtrSignature = "__OTR__";

extern "C" uint8_t GameEngine_OTRSigCheck(const char* data) {
    if (data == nullptr) {
        return 0;
    }
    return strncmp(data, sOtrSignature, strlen(sOtrSignature)) == 0;
}

extern "C" void GameEngine_GetTextureInfo(const char* path, int32_t* width, int32_t* height, float* scale, bool* custom) {
    if(GameEngine_OTRSigCheck(path) != 1){
        *custom = false;
        return;
    }
    std::shared_ptr<Fast::Texture> tex = std::static_pointer_cast<Fast::Texture>(
        Ship::Context::GetInstance()->GetResourceManager()->LoadResourceProcess(path));
    *width = tex->Width;
    *height = tex->Height;
    *scale = tex->VPixelScale;
    *custom = tex->Flags & (1 << 0);
}

extern "C" float __cosf(float angle) throw() {
    return gCoopSameMath ? CoopMath_Cos(angle) : cosf(angle); // (@lan)
}

extern "C" float __sinf(float angle) throw() {
    return gCoopSameMath ? CoopMath_Sin(angle) : sinf(angle);
}

extern "C" float SIN_DEG(float angle) {
    return __sinf(M_DTOR * angle);
}
extern "C" float COS_DEG(float angle) {
    return __cosf(M_DTOR * angle);
}

struct TimedEntry {
    uint64_t duration;
    TimerAction action;
    int32_t* address;
    int32_t value;
    bool active;
};

std::vector<TimedEntry> gTimerTasks;

uint64_t Timer_GetCurrentMillis() {
    return SDL_GetTicks();
}

extern "C" s32 Timer_CreateTask(u64 time, TimerAction action, s32* address, s32 value) {
    const auto millis = Timer_GetCurrentMillis();
    TimedEntry entry = {
        .duration = millis + CYCLES_TO_MSEC_PC(time),
        .action = action,
        .address = address,
        .value = value,
        .active = true,
    };

    gTimerTasks.push_back(entry);

    return gTimerTasks.size() - 1;
}

// @lan: the game begins anew: what it wanted to do later doesn't count any more
extern "C" void Timer_Clear(void) {
    gTimerTasks.clear();
}

extern "C" void Timer_Increment(int32_t* address, int32_t value) {
    *address += value;
}

extern "C" void Timer_SetValue(int32_t* address, int32_t value) {
    *address = value;
}

void Timer_CompleteTask(TimedEntry& task) {
    if (task.action != nullptr) {
        task.action(task.address, task.value);
    }
    task.active = false;
}

extern "C" void Timer_Update() {

    if (gTimerTasks.empty()) {
        return;
    }

    const auto millis = Timer_GetCurrentMillis();

    for (auto& task : gTimerTasks) {
        if (task.active && millis >= task.duration) {
            Timer_CompleteTask(task);
        }
    }
}

// Gets the width of the main ImGui window
extern "C" uint32_t OTRGetCurrentWidth() {
    return GameEngine::Instance->context->GetWindow()->GetWidth();
}

// Gets the height of the main ImGui window
extern "C" uint32_t OTRGetCurrentHeight() {
    return GameEngine::Instance->context->GetWindow()->GetHeight();
}

extern "C" float OTRGetHUDAspectRatio() {
    if (CVarGetInteger("gHUDAspectRatio.Enabled", 0) == 0 || CVarGetInteger("gHUDAspectRatio.X", 0) == 0 || CVarGetInteger("gHUDAspectRatio.Y", 0) == 0) {
        return GameEngine_GetAspectRatio();
    }
    return ((float)CVarGetInteger("gHUDAspectRatio.X", 1) / (float)CVarGetInteger("gHUDAspectRatio.Y", 1));
}

extern "C" float OTRGetDimensionFromLeftEdge(float v) {
    auto interpreter = GameEngine_GetInterpreter();
    return (interpreter->mNativeDimensions.width / 2 - interpreter->mNativeDimensions.height / 2 * CoopAspect(interpreter->mCurDimensions.aspect_ratio) + (v));
}

extern "C" float OTRGetDimensionFromRightEdge(float v) {
    auto interpreter = GameEngine_GetInterpreter();
    return (interpreter->mNativeDimensions.width / 2 + interpreter->mNativeDimensions.height / 2 * CoopAspect(interpreter->mCurDimensions.aspect_ratio) -
            (interpreter->mNativeDimensions.width - v));
}

extern "C" float OTRGetDimensionFromLeftEdgeForcedAspect(float v, float aspectRatio) {
    auto interpreter = GameEngine_GetInterpreter();
    return (interpreter->mNativeDimensions.width / 2 - interpreter->mNativeDimensions.height / 2 * CoopAspect(aspectRatio > 0 ? aspectRatio : interpreter->mCurDimensions.aspect_ratio) + (v));
}

extern "C" float OTRGetDimensionFromRightEdgeForcedAspect(float v, float aspectRatio) {
    auto interpreter = GameEngine_GetInterpreter();
    return (interpreter->mNativeDimensions.width / 2 + interpreter->mNativeDimensions.height / 2 * CoopAspect(aspectRatio > 0 ? aspectRatio : interpreter->mCurDimensions.aspect_ratio) -
            (interpreter->mNativeDimensions.width - v));
}

extern "C" float OTRGetDimensionFromLeftEdgeOverride(float v) {
    return OTRGetDimensionFromLeftEdgeForcedAspect(v, OTRGetHUDAspectRatio());
}

extern "C" float OTRGetDimensionFromRightEdgeOverride(float v) {
    return OTRGetDimensionFromRightEdgeForcedAspect(v, OTRGetHUDAspectRatio());
}

// Gets the width of the current render target area
extern "C" uint32_t OTRGetGameRenderWidth() {
    auto interpreter = GameEngine_GetInterpreter();
    return interpreter->mCurDimensions.width;
}

// Gets the height of the current render target area
extern "C" uint32_t OTRGetGameRenderHeight() {
    auto interpreter = GameEngine_GetInterpreter();
    return interpreter->mCurDimensions.height;
}

extern "C" int16_t OTRGetRectDimensionFromLeftEdge(float v) {
    return ((int) floorf(OTRGetDimensionFromLeftEdge(v)));
}

extern "C" int16_t OTRGetRectDimensionFromRightEdge(float v) {
    return ((int) ceilf(OTRGetDimensionFromRightEdge(v)));
}

extern "C" int16_t OTRGetRectDimensionFromLeftEdgeForcedAspect(float v, float aspectRatio) {
    return ((int) floorf(OTRGetDimensionFromLeftEdgeForcedAspect(v, aspectRatio)));
}

extern "C" int16_t OTRGetRectDimensionFromRightEdgeForcedAspect(float v, float aspectRatio) {
    return ((int) ceilf(OTRGetDimensionFromRightEdgeForcedAspect(v, aspectRatio)));
}

extern "C" int16_t OTRGetRectDimensionFromLeftEdgeOverride(float v) {
    return OTRGetRectDimensionFromLeftEdgeForcedAspect(v, OTRGetHUDAspectRatio());
}

extern "C" int16_t OTRGetRectDimensionFromRightEdgeOverride(float v) {
    return OTRGetRectDimensionFromRightEdgeForcedAspect(v, OTRGetHUDAspectRatio());
}

extern "C" int32_t OTRConvertHUDXToScreenX(int32_t v) {
    auto interpreter = GameEngine_GetInterpreter();
    float gameAspectRatio = interpreter->mCurDimensions.aspect_ratio;
    int32_t gameHeight = interpreter->mCurDimensions.height;
    int32_t gameWidth = interpreter->mCurDimensions.width;
    float hudAspectRatio = 4.0f / 3.0f;
    int32_t hudHeight = gameHeight;
    int32_t hudWidth = hudHeight * hudAspectRatio;
    float hudScreenRatio = (hudWidth / 320.0f);
    float hudCoord = v * hudScreenRatio;
    float gameOffset = (gameWidth - hudWidth) / 2;
    float gameCoord = hudCoord + gameOffset;
    float gameScreenRatio = (320.0f / gameWidth);
    float screenScaledCoord = gameCoord * gameScreenRatio;
    int32_t screenScaledCoordInt = screenScaledCoord;
    return screenScaledCoordInt;
}

// Ends the game as Quit in the menu does
extern "C" void GameEngine_Quit(void) {
    Ship::Context::GetInstance()->GetWindow()->Close();
}

extern "C" void* GameEngine_Malloc(size_t size) {
    MemoryPool.push_back(new uint8_t[size]);
    return (void*) MemoryPool.back();
}

extern "C" void GameEngine_Free(void* ptr) {
    for (auto it = MemoryPool.begin(); it != MemoryPool.end(); ++it) {
        if (*it == ptr) {
            free(ptr);
            MemoryPool.erase(it);
            break;
        }
    }
}
