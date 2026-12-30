#include "ImguiUI.h"
#include "port/handheld/Handheld.h"
#include "port/handheld/ArTable.h"
#include "port/handheld/TouchPad.h"
#include "UIWidgets.h"
#include "ResolutionEditor.h"

#include <spdlog/spdlog.h>
#include <imgui.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include "libultraship/src/Context.h"

#include <imgui_internal.h>
#include <libultraship/libultraship.h>
#include <Fast3D/interpreter.h>
#include "port/Engine.h"
#include "port/vr/VRManager.h"
#include "port/CoopUpdate.h"
#include "coop_version.h"
#include "port/notification/notification.h"
#include "port/net/CoopNet.h"
#include "port/net/CoopNetMenu.h"
#include "utils/StringHelper.h"

#ifdef __SWITCH__
#include <port/switch/SwitchImpl.h>
#include <port/switch/SwitchPerformanceProfiles.h>
#endif

extern "C" {
#include "sys.h"
#include <sf64audio_provisional.h>
#include <sf64context.h>
}

// @mobile: what the headset itself and a phone or tablet have in common: there's no window, no keyboard, and one way each for the
// picture and the sound
#if defined(VR_STANDALONE) || defined(HANDHELD)
#define ON_DEVICE 1
#endif

namespace GameUI {
std::shared_ptr<GameMenuBar> mGameMenuBar;
std::shared_ptr<Ship::GuiWindow> mConsoleWindow;
std::shared_ptr<Ship::GuiWindow> mStatsWindow;
std::shared_ptr<Ship::GuiWindow> mInputEditorWindow;
std::shared_ptr<Ship::GuiWindow> mGfxDebuggerWindow;
std::shared_ptr<Notification::Window> mNotificationWindow;
std::shared_ptr<AdvancedResolutionSettings::AdvancedResolutionSettingsWindow> mAdvancedResolutionSettingsWindow;

void SetupGuiElements() {
    auto gui = Ship::Context::GetInstance()->GetWindow()->GetGui();

    auto& style = ImGui::GetStyle();
    style.FramePadding = ImVec2(4.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
#ifdef HANDHELD
    // @mobile: for a finger
    style.FramePadding = ImVec2(6.0f, 10.0f);
    style.GrabMinSize = 20.0f;
    style.ScrollbarSize = 18.0f;
#endif
    style.Colors[ImGuiCol_MenuBarBg] = UIWidgets::Colors::DarkGray;

    mGameMenuBar = std::make_shared<GameMenuBar>("gOpenMenuBar", CVarGetInteger("gOpenMenuBar", 0));
    gui->SetMenuBar(mGameMenuBar);

    if (gui->GetMenuBar() && !gui->GetMenuBar()->IsVisible()) {
#if defined(__SWITCH__) || defined(__WIIU__)
        Notification::Emit({ .message = "Press - to access enhancements menu", .remainingTime = 10.0f });
#elif defined(HANDHELD)
        Notification::Emit({ .message = "The menu is behind the button at the top, or \"back\" on a gamepad", .remainingTime = 8.0f });
#elif !defined(VR_STANDALONE) // @quest: the headset shows notes like this only in the menu itself
        Notification::Emit({ .message = "Press F1 to access enhancements menu", .remainingTime = 10.0f });
#endif
    }

    mStatsWindow = gui->GetGuiWindow("Stats");
    if (mStatsWindow == nullptr) {
        SPDLOG_ERROR("Could not find stats window");
    }

    mConsoleWindow = gui->GetGuiWindow("Console");
    if (mConsoleWindow == nullptr) {
        SPDLOG_ERROR("Could not find console window");
    }

    mInputEditorWindow = gui->GetGuiWindow("Input Editor");
    if (mInputEditorWindow == nullptr) {
        SPDLOG_ERROR("Could not find input editor window");
        return;
    }

    mGfxDebuggerWindow = gui->GetGuiWindow("GfxDebuggerWindow");
    if (mGfxDebuggerWindow == nullptr) {
        SPDLOG_ERROR("Could not find input GfxDebuggerWindow");
    }

    mAdvancedResolutionSettingsWindow = std::make_shared<AdvancedResolutionSettings::AdvancedResolutionSettingsWindow>("gAdvancedResolutionEditorEnabled", "Advanced Resolution Settings");
    gui->AddGuiWindow(mAdvancedResolutionSettingsWindow);
#ifdef HANDHELD
    auto touchPad = std::make_shared<TouchPad::Window>("", true, "Buttons on the screen");
    gui->AddGuiWindow(touchPad);
    touchPad->Show();
    auto table = std::make_shared<ArTable::Window>("", true, "AR");
    gui->AddGuiWindow(table);
    table->Show();
#endif
    mNotificationWindow = std::make_shared<Notification::Window>("gNotifications", "Notifications Window");
    gui->AddGuiWindow(mNotificationWindow);
    mNotificationWindow->Show();
}

#ifdef VR_STANDALONE
// @quest: takes the menu's place while there is no game data on the headset: what is missing and where it goes
class GameDataNote : public Ship::GuiMenuBar {
  public:
    GameDataNote(bool unreadable) : Ship::GuiMenuBar("", true), mUnreadable(unreadable) {
    }

  protected:
    void DrawElement() override {
        const ImVec2 size = ImGui::GetWindowSize();
        const float margin = size.x * 0.06f;
        ImGui::SetCursorPos(ImVec2(margin, margin));
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(size.x - margin);
        ImGui::TextUnformatted(mUnreadable ? "The game data on this headset can't be read"
                                           : "The game data isn't on this headset yet");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted(mUnreadable
                                   ? "The file sf64.o2r is here, but it is damaged, not complete, or not from this "
                                     "game. Copy it to the headset again:"
                                   : COOP_PRODUCT_NAME " needs one more file, sf64.o2r. The PC version makes it from "
                                                       "your own Star Fox 64 ROM and keeps it in its folder.");
        ImGui::Spacing();
        ImGui::BulletText("Connect the headset to the PC with a USB cable, and allow the PC to see its files.");
        ImGui::BulletText("Copy sf64.o2r into this folder of the headset:");
        ImGui::Indent();
        std::string folder = Ship::Context::GetPathRelativeToAppDirectory("");
        if (const size_t shown = folder.find("Android/data/"); shown != std::string::npos) {
            folder.erase(0, shown); // (a PC shows the headset's folders from there on)
        }
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.4f, 1.0f), "%s", folder.c_str());
        ImGui::Unindent();
        ImGui::BulletText("Quit here, and start the game again.");
        ImGui::Spacing();
        ImGui::Spacing();
        if (ImGui::Button("Quit", ImVec2(ImGui::GetFontSize() * 9.0f, ImGui::GetFontSize() * 2.5f))) {
            Ship::Context::GetInstance()->GetWindow()->Close();
        }
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
    }
    void InitElement() override {
    }
    void UpdateElement() override {
    }

  private:
    bool mUnreadable;
};

void SetupGameDataNote(bool unreadable) {
    Ship::Context::GetInstance()->GetWindow()->GetGui()->SetMenuBar(std::make_shared<GameDataNote>(unreadable));
}
#endif

void Destroy() {
    auto gui = Ship::Context::GetInstance()->GetWindow()->GetGui();
    gui->RemoveAllGuiWindows();

    mAdvancedResolutionSettingsWindow = nullptr;
    mConsoleWindow = nullptr;
    mStatsWindow = nullptr;
    mInputEditorWindow = nullptr;
    mNotificationWindow = nullptr;
}

std::string GetWindowButtonText(const char* text, bool menuOpen) {
    char buttonText[100] = "";
    if (menuOpen) {
        strcat(buttonText, ICON_FA_CHEVRON_RIGHT " ");
    }
    strcat(buttonText, text);
    if (!menuOpen) { strcat(buttonText, "  "); }
    return buttonText;
}
}

static const char* filters[3] = {
#ifdef __WIIU__
        "",
#else
        "Three-Point",
#endif
        "Linear", "None"
};

static const char* voiceLangs[] = {
    "Original", /*"Japanese",*/ "Lylat"
};
static const char* voiceLangsSPA[] = {
    "Español", /*"Japanese",*/ "Lylat"
};

void DrawSpeakerPositionEditor() {
    static ImVec2 lastCanvasPos;
    ImGui::Text("Speaker Position Editor");
    ImVec2 canvasSize = ImVec2(200, 200); // Static canvas size
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 center = ImVec2(canvasPos.x + canvasSize.x / 2, canvasPos.y + canvasSize.y / 2);

    // Speaker positions
    static ImVec2 speakerPositions[4];
    static bool initialized = false;
    static float radius = 80.0f;

    // Reset positions if canvas position changed (window resized/moved)
    if (!initialized || (lastCanvasPos.x != canvasPos.x || lastCanvasPos.y != canvasPos.y)) {
        const char* cvarNames[4] = { "gPositionFrontLeft", "gPositionFrontRight", "gPositionRearLeft", "gPositionRearRight" };
        float angles[4] = { 240.f, 300.f, 160.f, 20.f }; // Default angles
        
        for (int i = 0; i < 4; i++) {
            int savedAngle = CVarGetInteger(cvarNames[i], -1);
            if (savedAngle != -1) {
                angles[i] = static_cast<float>(savedAngle);
            }

            float rad = angles[i] * (M_PI / 180.0f);
            speakerPositions[i] = ImVec2(center.x + radius * cosf(rad), center.y + radius * sinf(rad));
        }
        initialized = true;
        lastCanvasPos = canvasPos;
    }

    // Draw canvas
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y), IM_COL32(26, 26, 26, 255));
    drawList->AddCircleFilled(center, 5.0f, IM_COL32(255, 255, 255, 255)); // Central person

    // Draw circle line for speaker positions
    drawList->AddCircle(center, radius, IM_COL32(163, 163, 163, 255), 100);

    // Add markers at 0, 22.5, 45, etc.
    for (float angle = 0; angle < 360; angle += 22.5f) {
        float rad = angle * (M_PI / 180.0f);
        ImVec2 markerStart = ImVec2(center.x + (radius - 5) * cosf(rad), center.y + (radius - 5) * sinf(rad));
        ImVec2 markerEnd = ImVec2(center.x + radius * cosf(rad), center.y + radius * sinf(rad));
        drawList->AddLine(markerStart, markerEnd, IM_COL32(163, 163, 163, 255));
    }

    const char* speakerLabels[4] = { "L", "R", "RL", "RR" };
    const char* cvarNames[4] = { "gPositionFrontLeft", "gPositionFrontRight", "gPositionRearLeft", "gPositionRearRight" };

    const float snapThreshold = 2.5f; // Degrees within which snapping occurs

    for (int i = 0; i < 4; i++) {
        // Draw speaker as a darker blue circle
        drawList->AddCircleFilled(speakerPositions[i], 10.0f, IM_COL32(34, 52, 78, 255)); // Dark blue color
        drawList->AddText(ImVec2(speakerPositions[i].x - 6, speakerPositions[i].y - 6), IM_COL32(255, 255, 255, 255), speakerLabels[i]);

        // Handle dragging
        ImGui::SetCursorScreenPos(ImVec2(speakerPositions[i].x - 10, speakerPositions[i].y - 10));
        ImGui::InvisibleButton(speakerLabels[i], ImVec2(20, 20));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            ImVec2 mouseDelta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
            ImVec2 newPos = ImVec2(speakerPositions[i].x + mouseDelta.x, speakerPositions[i].y + mouseDelta.y);

            // Constrain position to the circle
            ImVec2 direction = ImVec2(newPos.x - center.x, newPos.y - center.y);
            float length = sqrtf(direction.x * direction.x + direction.y * direction.y);
            ImVec2 constrainedPos = ImVec2(center.x + (direction.x / length) * radius, center.y + (direction.y / length) * radius);

            // Calculate angle of the constrained position
            float angle = atan2f(constrainedPos.y - center.y, constrainedPos.x - center.x) * (180.0f / M_PI);
            if (angle < 0) angle += 360.0f;

            // Snap to the nearest 22.5-degree marker if within the snap threshold
            float snappedAngle = roundf(angle / 22.5f) * 22.5f;
            if (fabsf(snappedAngle - angle) <= snapThreshold) {
                float rad = snappedAngle * (M_PI / 180.0f);
                constrainedPos = ImVec2(center.x + radius * cosf(rad), center.y + radius * sinf(rad));
            }

            speakerPositions[i] = constrainedPos;
            ImGui::ResetMouseDragDelta();

            // Save the updated angle to CVar after dragging
            float updatedAngle = atan2f(speakerPositions[i].y - center.y, speakerPositions[i].x - center.x) * (180.0f / M_PI);
            if (updatedAngle < 0) updatedAngle += 360.0f;
            CVarSetInteger(cvarNames[i], static_cast<int>(updatedAngle));
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame(); // Mark for saving
        }

        // Calculate angle and save to CVar
        float angle = atan2f(speakerPositions[i].y - center.y, speakerPositions[i].x - center.x) * (180.0f / M_PI);
        if (angle < 0) angle += 360.0f;
        CVarSetInteger(cvarNames[i], static_cast<int>(angle));
    }

    // Reset cursor position for button placement
    ImGui::SetCursorScreenPos(ImVec2(canvasPos.x, canvasPos.y + canvasSize.y + 10));
    if (ImGui::Button("Reset Positions")) {
        float defaultAngles[4] = { 240.f, 300.f, 160.f, 20.f };
        for (int i = 0; i < 4; i++) {
            float rad = defaultAngles[i] * (M_PI / 180.0f);
            speakerPositions[i] = ImVec2(center.x + radius * cosf(rad), center.y + radius * sinf(rad));
            CVarSetInteger(cvarNames[i], static_cast<int>(defaultAngles[i]));
        }
        Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }

    // Reset cursor position to ensure canvas size remains static
    ImGui::SetCursorScreenPos(ImVec2(canvasPos.x, canvasPos.y + canvasSize.y + 10));
}

static const char* groundFlickerModes[] = { "Off", "On (N64-like)", "On (no vanishing)" };

void DrawSettingsMenu(){
    if(UIWidgets::BeginMenu("Settings")){
        if (UIWidgets::BeginMenu("Audio")) {
            UIWidgets::CVarSliderFloat("Master Volume", "gGameMasterVolume", 0.0f, 1.0f, 1.0f, {
                .format = "%.0f%%",
                .isPercentage = true,
            });
            if (UIWidgets::CVarSliderFloat("Main Music Volume", "gMainMusicVolume", 0.0f, 1.0f, 1.0f, {
                .format = "%.0f%%",
                .isPercentage = true,
            })) {
                float val = CVarGetFloat("gMainMusicVolume", 1.0f) * 100;
                gSaveFile.save.data.musicVolume = (u8) val;
                Audio_SetVolume(AUDIO_TYPE_MUSIC, (u8) val);
            }
            if (UIWidgets::CVarSliderFloat("Voice Volume", "gVoiceVolume", 0.0f, 1.0f, 1.0f, {
                .format = "%.0f%%",
                .isPercentage = true,
            })) {
                float val = CVarGetFloat("gVoiceVolume", 1.0f) * 100;
                gSaveFile.save.data.voiceVolume = (u8) val;
                Audio_SetVolume(AUDIO_TYPE_VOICE, (u8) val);
            }
            if (UIWidgets::CVarSliderFloat("Sound Effects Volume", "gSFXMusicVolume", 0.0f, 1.0f, 1.0f, {
                .format = "%.0f%%",
                .isPercentage = true,
            })) {
                float val = CVarGetFloat("gSFXMusicVolume", 1.0f) * 100;
                gSaveFile.save.data.sfxVolume = (u8) val;
                Audio_SetVolume(AUDIO_TYPE_SFX, (u8) val);
            }

#ifndef ON_DEVICE // @quest: the headset has one kind of sound output, in stereo
            static std::unordered_map<Ship::AudioBackend, const char*> audioBackendNames = {
                    { Ship::AudioBackend::WASAPI, "Windows Audio Session API" },
                    { Ship::AudioBackend::SDL, "SDL" },
            };

            ImGui::Text("Audio API (Needs reload)");
            auto currentAudioBackend = Ship::Context::GetInstance()->GetAudio()->GetCurrentAudioBackend();

            if (Ship::Context::GetInstance()->GetAudio()->GetAvailableAudioBackends()->size() <= 1) {
                UIWidgets::DisableComponent(ImGui::GetStyle().Alpha * 0.5f);
            }
            if (ImGui::BeginCombo("##AApi", audioBackendNames[currentAudioBackend])) {
                for (uint8_t i = 0; i < Ship::Context::GetInstance()->GetAudio()->GetAvailableAudioBackends()->size(); i++) {
                    auto backend = Ship::Context::GetInstance()->GetAudio()->GetAvailableAudioBackends()->data()[i];
                    if (ImGui::Selectable(audioBackendNames[backend], backend == currentAudioBackend)) {
                        Ship::Context::GetInstance()->GetAudio()->SetCurrentAudioBackend(backend);
                    }
                }
                ImGui::EndCombo();
            }
            if (Ship::Context::GetInstance()->GetAudio()->GetAvailableAudioBackends()->size() <= 1) {
                UIWidgets::ReEnableComponent("");
            }
            
            UIWidgets::PaddedEnhancementCheckbox("Surround 5.1 (Needs reload)", "gAudioChannelsSetting", 1, 0);
            
            if (CVarGetInteger("gAudioChannelsSetting", 0) == 1) {
                // Subwoofer threshold
                UIWidgets::CVarSliderInt("Subwoofer threshold (Hz)", "gSubwooferThreshold", 10u, 1000u, 80u, {
                    .tooltip = "The threshold for the subwoofer to be activated. Any sound under this frequency will be played on the subwoofer.",
                    .format = "%d",
                });

                // Rear music volume slider
                UIWidgets::CVarSliderFloat("Rear music volume", "gVolumeRearMusic", 0.0f, 1.0f, 1.0f, {
                    .format = "%.0f%%",
                    .isPercentage = true,
                });

                // Configurable positioning of speakers
                DrawSpeakerPositionEditor();
            }
#endif

            ImGui::EndMenu();
        }
        
#ifdef ON_DEVICE
        // @quest: only what the game data already has: more languages are added on a PC
        if (!GameEngine::HasVersion(SF64_VER_JP) &&
            (GameEngine::HasVersion(SF64_VER_EU) || GameEngine::HasVersion(SF64_VER_EU_SPA))) {
#else
        if (!GameEngine::HasVersion(SF64_VER_JP) || GameEngine::HasVersion(SF64_VER_EU)) {
#endif
            UIWidgets::Spacer(0);
            if (UIWidgets::BeginMenu("Language")) {
                ImGui::Dummy(ImVec2(150, 0.0f));
                if (!GameEngine::HasVersion(SF64_VER_JP) && (GameEngine::HasVersion(SF64_VER_EU) || GameEngine::HasVersion(SF64_VER_EU_SPA))) {
                    ImGui::BeginDisabled(CoopNet_IsOn()); // (@lan: the game waits for the end of a line: the same for everybody)
                    if (GameEngine::HasVersion(SF64_VER_EU_SPA)) {
                        //UIWidgets::Spacer(0);
                        if (UIWidgets::CVarCombobox("Voices", "gVoiceLanguage", voiceLangsSPA, 
                            {
                                .tooltip = "Changes the language of the voice acting in the game",
                                .defaultIndex = 0,
                            })) {
                                Audio_SetVoiceLanguage(CVarGetInteger("gVoiceLanguage", 0));
                            };
                    } else {
                        //UIWidgets::Spacer(0);
                        if (UIWidgets::CVarCombobox("Voices", "gVoiceLanguage", voiceLangs, 
                            {
                                .tooltip = "Changes the language of the voice acting in the game",
                                .defaultIndex = 0,
                            })) {
                                Audio_SetVoiceLanguage(CVarGetInteger("gVoiceLanguage", 0));
                            };
                    }
                    ImGui::EndDisabled();
                } else {
                    if (UIWidgets::Button("Install JP/EU Audio")) {
                        if (GameEngine::GenAssetFile(false)){
                            GameEngine::ShowMessage("Success", "Audio assets installed. Changes will be applied on the next startup.", SDL_MESSAGEBOX_INFORMATION);
                        }
                        Ship::Context::GetInstance()->GetWindow()->Close();
                    }
                }
                ImGui::EndMenu();
            }
        }
        
        UIWidgets::Spacer(0);

#ifdef HANDHELD
        TouchPad::DrawMenu();

        UIWidgets::Spacer(0);
#endif

        if (UIWidgets::BeginMenu("Controller")) {
#ifdef HANDHELD
            ImGui::Dummy(ImVec2(220.0f, 0.0f));
#endif
            UIWidgets::WindowButton("Controller Mapping", "gInputEditorWindow", GameUI::mInputEditorWindow);

            UIWidgets::Spacer(0);

#ifndef ON_DEVICE // @quest: the headset's menu has a pointer
            UIWidgets::CVarCheckbox("Menubar Controller Navigation", "gControlNav", {
                .tooltip = "Allows controller navigation of the SOH menu bar (Settings, Enhancements,...)\nCAUTION: This will disable game inputs while the menubar is visible.\n\nD-pad to move between items, A to select, and X to grab focus on the menu bar\n\nIt does nothing in VR, where the headset has a menu of its own"
            });
#endif

            UIWidgets::CVarCheckbox("Invert Y Axis", "gInvertYAxis",{
                .tooltip = "Inverts the Y axis for controlling vehicles"
            });

            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }

    ImGui::SetCursorPosY(0.0f);
    if (UIWidgets::BeginMenu("Graphics")) {
#ifndef ON_DEVICE // @quest: about the game's window; the headset's picture is in the VR menu
        UIWidgets::WindowButton("Resolution Editor", "gAdvancedResolutionEditorEnabled", GameUI::mAdvancedResolutionSettingsWindow);

        UIWidgets::Spacer(0);
#endif
#ifdef HANDHELD
        UIWidgets::CVarSliderFloat("Size of the menu", "gMobile.MenuSize", 0.7f, 1.6f, 1.0f, {
            .format = "%.2f",
            .step = 0.05f,
        });
        if (UIWidgets::CVarSliderFloat("Resolution", "gInternalResolution", 0.4f, 1.0f, 1.0f, {
            .tooltip = "The share of the screen's own resolution that the game is drawn in. Less makes it faster, and the battery "
                       "lasts longer",
            .format = "%.2f",
            .step = 0.05f,
        })) {
            Ship::Context::GetInstance()->GetWindow()->SetResolutionMultiplier(CVarGetFloat("gInternalResolution", 1.0f));
        }
#endif

        // Previously was running every frame, and nothing was setting it? Maybe a bad copy/paste?
        // Ship::Context::GetInstance()->GetWindow()->SetResolutionMultiplier(CVarGetFloat("gInternalResolution", 1));
        // UIWidgets::Tooltip("Multiplies your output resolution by the value inputted, as a more intensive but effective form of anti-aliasing");
#ifndef __WIIU__
#ifndef VR_STANDALONE // @quest: (as above)
        UIWidgets::CVarCheckbox("Auto resolution (keep 60 FPS)", "gAutoResolution", {
#ifdef HANDHELD
            .tooltip = "When there are fewer than 60 pictures a second, the resolution goes down a little at a time until "
                       "they're back at 60 (no lower than 720p). The setting above stays as it is",
#else
            .tooltip = "When the game window drops below 60 frames a second, its resolution goes down a little at a "
                       "time until it's back at 60 (no lower than 720p). Your Internal Resolution setting isn't "
                       "changed. In VR the headset's frames count instead, and the headset keeps its resolution unless "
                       "the window is already at 720p",
#endif
            .defaultValue = true,
        });
#endif
#ifdef ON_DEVICE // @quest: the headset's graphics chip has no more than 4
        if (UIWidgets::CVarSliderInt("MSAA: %d", "gMSAAValue", 1, 4, 1, {
            .tooltip = "Smoother edges, with 2 or 4 samples for every pixel. Costs speed"
        })) {
#else
        if (UIWidgets::CVarSliderInt("MSAA: %d", "gMSAAValue", 1, 8, 1, {
            .tooltip = "Activates multi-sample anti-aliasing when above 1x up to 8x for 8 samples for every pixel"
        })) {
#endif
            Ship::Context::GetInstance()->GetWindow()->SetMsaaLevel(CVarGetInteger("gMSAAValue", 1));
        }
#endif

        UIWidgets::CVarSliderInt("Scenery draw distance: %d%%", "gSceneryDrawDistance", 100, 400, 100, {
            .tooltip = "How far ahead buildings, trees, rocks, Meteo's asteroids and other scenery appear in on-rails "
                       "levels, so they come into view in the distance instead of popping in. 100% is the original "
                       "game. Enemies still appear exactly when they always do. Raising it works in the pause menu "
                       "too; lowering it takes effect as you fly on."
        });
        UIWidgets::CVarCheckbox("Fade in scenery", "gSceneryFadeIn", {
            .tooltip = "Buildings, trees, rocks, asteroids and other scenery fade in over a moment when they appear in the "
                       "distance, instead of popping in. It's a fine dither pattern, not see-through blending, so "
                       "nothing ever shows through anything else. Enemies and other objects are not faded."
        });
#ifdef ON_DEVICE
        UIWidgets::CVarCombobox("Ground flicker fix", "gZFightingMode", groundFlickerModes, {
            .tooltip = "Keeps flat details on the ground (roads, markings) from flickering against it",
            .defaultIndex = 1,
        });
#endif

#ifndef VR_STANDALONE // @quest: about the game's window (the headset has its own refresh rate, in the VR menu)
        { // FPS Slider
            const int minFps = 30;
#ifdef HANDHELD
            static int maxFps = 144;
#else
            static int maxFps = 360;
#endif
            int currentFps = 0;
        #ifdef __WIIU__
            UIWidgets::Spacer(0);
            // only support divisors of 60 on the Wii U
            if (currentFps > 60) {
                currentFps = 60;
            } else {
                currentFps = 60 / (60 / currentFps);
            }

            int fpsSlider = 1;
            if (currentFps == 30) {
                ImGui::Text("FPS: Original (30)");
            } else {
                ImGui::Text("FPS: %d", currentFps);
                if (currentFps == 30) {
                    fpsSlider = 2;
                } else { // currentFps == 60
                    fpsSlider = 3;
                }
            }
            if (CVarGetInteger("gMatchRefreshRate", 0)) {
                UIWidgets::DisableComponent(ImGui::GetStyle().Alpha * 0.5f);
            }

            if (ImGui::Button(" - ##WiiUFPS")) {
                fpsSlider--;
            }
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 7.0f);

            UIWidgets::Spacer(0);

            ImGui::PushItemWidth(std::min((ImGui::GetContentRegionAvail().x - 60.0f), 260.0f));
            ImGui::SliderInt("##WiiUFPSSlider", &fpsSlider, 1, 3, "", ImGuiSliderFlags_AlwaysClamp);
            ImGui::PopItemWidth();

            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() - 7.0f);
            if (ImGui::Button(" + ##WiiUFPS")) {
                fpsSlider++;
            }

            if (CVarGetInteger("gMatchRefreshRate", 0)) {
                UIWidgets::ReEnableComponent("");
            }
            if (fpsSlider > 3) {
                fpsSlider = 3;
            } else if (fpsSlider < 1) {
                fpsSlider = 1;
            }

            if (fpsSlider == 1) {
                currentFps = 20;
            } else if (fpsSlider == 2) {
                currentFps = 30;
            } else if (fpsSlider == 3) {
                currentFps = 60;
            }
            CVarSetInteger("gInterpolationFPS", currentFps);
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        #else
            bool matchingRefreshRate = CVarGetInteger("gMatchRefreshRate", 0);
            UIWidgets::CVarSliderInt((currentFps == 30) ? "FPS: Original (30)" : "FPS: %d", "gInterpolationFPS", minFps, maxFps, 60, {
                .disabled = matchingRefreshRate
            });
        #endif
            UIWidgets::Tooltip(
                "Uses Matrix Interpolation to create extra frames, resulting in smoother graphics. This is purely "
                "visual and does not impact game logic, execution of glitches etc.\n\n"
                "A higher target FPS than your monitor's refresh rate will waste resources, and might give a worse result."
            );
        } // END FPS Slider

        UIWidgets::PaddedEnhancementCheckbox("Match Refresh Rate", "gMatchRefreshRate", true, false);
        UIWidgets::Tooltip("Matches interpolation value to the refresh rate of your display.");

#ifndef HANDHELD
        if (Ship::Context::GetInstance()->GetWindow()->GetWindowBackend() == Ship::WindowBackend::FAST3D_DXGI_DX11) {
            UIWidgets::PaddedEnhancementCheckbox("Render parallelization","gRenderParallelization", true, false, {}, {}, {}, true);
            UIWidgets::Tooltip(
                "This setting allows the CPU to work on one frame while GPU works on the previous frame.\n"
                "Recommended if you can't reach the FPS you set, despite it being set below your refresh rate "
                "or if you notice other performance problems.\n"
                "Adds up to one frame of input lag under certain scenarios.");
        }
      
        UIWidgets::PaddedSeparator(true, true, 3.0f, 3.0f);

        static std::unordered_map<Ship::WindowBackend, const char*> windowBackendNames = {
                { Ship::WindowBackend::FAST3D_DXGI_DX11, "DirectX" },
                { Ship::WindowBackend::FAST3D_SDL_OPENGL, "OpenGL"},
                { Ship::WindowBackend::FAST3D_SDL_METAL, "Metal" }
        };

        ImGui::Text("Renderer API (Needs reload)");
        Ship::WindowBackend runningWindowBackend = Ship::Context::GetInstance()->GetWindow()->GetWindowBackend();
        Ship::WindowBackend configWindowBackend;
        int configWindowBackendId = Ship::Context::GetInstance()->GetConfig()->GetInt("Window.Backend.Id", -1);
        if (configWindowBackendId != -1 && configWindowBackendId < static_cast<int>(Ship::WindowBackend::WINDOW_BACKEND_COUNT)) {
            configWindowBackend = static_cast<Ship::WindowBackend>(configWindowBackendId);
        } else {
            configWindowBackend = runningWindowBackend;
        }

        if (Ship::Context::GetInstance()->GetWindow()->GetAvailableWindowBackends()->size() <= 1) {
            UIWidgets::DisableComponent(ImGui::GetStyle().Alpha * 0.5f);
        }
        if (ImGui::BeginCombo("##RApi", windowBackendNames[configWindowBackend])) {
            for (size_t i = 0; i < Ship::Context::GetInstance()->GetWindow()->GetAvailableWindowBackends()->size(); i++) {
                auto backend = Ship::Context::GetInstance()->GetWindow()->GetAvailableWindowBackends()->data()[i];
                if (ImGui::Selectable(windowBackendNames[backend], backend == configWindowBackend)) {
                    Ship::Context::GetInstance()->GetConfig()->SetInt("Window.Backend.Id", static_cast<int>(backend));
                    Ship::Context::GetInstance()->GetConfig()->SetString("Window.Backend.Name",
                                                                        windowBackendNames[backend]);
                    Ship::Context::GetInstance()->GetConfig()->Save();
                }
            }
            ImGui::EndCombo();
        }
        if (Ship::Context::GetInstance()->GetWindow()->GetAvailableWindowBackends()->size() <= 1) {
            UIWidgets::ReEnableComponent("");
        }

        if (Ship::Context::GetInstance()->GetWindow()->CanDisableVerticalSync()) {
            UIWidgets::PaddedEnhancementCheckbox("Enable Vsync", "gVsyncEnabled", true, false, false, "", UIWidgets::CheckboxGraphics::Cross, true);
            UIWidgets::Tooltip("Removes tearing, but clamps your max FPS to your displays refresh rate.");
        }

        if (Ship::Context::GetInstance()->GetWindow()->SupportsWindowedFullscreen()) {
            UIWidgets::PaddedEnhancementCheckbox("Windowed fullscreen", "gSdlWindowedFullscreen", true, false);
        }

        if (Ship::Context::GetInstance()->GetWindow()->GetGui()->SupportsViewports()) {
            UIWidgets::PaddedEnhancementCheckbox("Allow multi-windows", "gEnableMultiViewports", true, false, false, "", UIWidgets::CheckboxGraphics::Cross, true);
            UIWidgets::Tooltip("Allows windows to be able to be dragged off of the main game window. Requires a reload to take effect.");
        }
#endif // HANDHELD
#endif

        UIWidgets::PaddedEnhancementCheckbox("Enable Alternative Assets", "gEnhancements.Mods.AlternateAssets");
        // If more filters are added to LUS, make sure to add them to the filters list here
        ImGui::Text("Texture Filter (Needs reload)");
        UIWidgets::EnhancementCombobox("gTextureFilter", filters, 0);

        UIWidgets::PaddedEnhancementCheckbox("Apply Point Filtering to UI Elements", "gHUDPointFiltering", true, false, false, "", UIWidgets::CheckboxGraphics::Cross, true);
        UIWidgets::Spacer(0);

        Ship::Context::GetInstance()->GetWindow()->GetGui()->GetGameOverlay()->DrawSettings();

        ImGui::EndMenu();
    }
}

void DrawMenuBarIcon() {
    static bool gameIconLoaded = false;
    if (!gameIconLoaded) {
        // Ship::Context::GetInstance()->GetWindow()->GetGui()->LoadGuiTexture("Game_Icon", "textures/icons/gIcon.png", ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        gameIconLoaded = false;
    }

    if (Ship::Context::GetInstance()->GetWindow()->GetGui()->GetTextureByName("Game_Icon")) {
#ifdef __SWITCH__
        ImVec2 iconSize = ImVec2(20.0f, 20.0f);
        float posScale = 1.0f;
#elif defined(__WIIU__)
        ImVec2 iconSize = ImVec2(16.0f * 2, 16.0f * 2);
        float posScale = 2.0f;
#else
        ImVec2 iconSize = ImVec2(20.0f, 20.0f);
        float posScale = 1.5f;
#endif
        ImGui::SetCursorPos(ImVec2(5, 2.5f) * posScale);
        ImGui::Image(Ship::Context::GetInstance()->GetWindow()->GetGui()->GetTextureByName("Game_Icon"), iconSize);
        ImGui::SameLine();
        ImGui::SetCursorPos(ImVec2(25, 0) * posScale);
    }
}

// @vrcoop: in VR, Reset and Quit ask first. In the headset the pointer can slip, and either one ends the game for every
// player. Without a headset both work at once.
static bool sAskReset = false; // the question is about Reset, not Quit
static bool sAskNow = false;

static void ResetOrQuit(bool reset) {
    if (reset && CoopNet_IsOn()) {
        Net::Leave(); // @lan: the others' games would go on. This way everybody goes back to the title screen
    } else if (reset) {
        gNextGameState = GSTATE_BOOT;
    } else {
        Ship::Context::GetInstance()->GetWindow()->Close();
    }
}

static void AskOrDo(bool reset) {
#ifdef HANDHELD
    const bool ask = true; // @mobile: (a finger easily hits the wrong line)
#else
    const bool ask = VR::IsActive();
#endif
    if (ask) {
        sAskReset = reset;
        sAskNow = true;
    } else {
        ResetOrQuit(reset);
    }
}

// Called after the menu bar, in the same window, so OpenPopup and BeginPopupModal share one ID. (The headset and the
// monitor each have their own menu, so the question is only where it was asked.)
static void DrawQuestion() {
    static const char* kPopupId = "##ResetOrQuit";
    const bool asked = sAskNow;
    if (asked) {
        sAskNow = false;
        ImGui::OpenPopup(kPopupId);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kPopupId, nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        return;
    }
    if (ImGui::IsWindowAppearing() && !asked) {
        // The menu was closed with the question up, and is open again: drop it
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    const ImVec2 buttonSize(ImGui::GetFontSize() * 9.0f, ImGui::GetFontSize() * 2.5f);
    ImGui::TextUnformatted(sAskReset ? "Reset the game?" : "Quit the game?");
    if ((CVarGetInteger("gCoopSplitscreen", 0) != 0) || CoopNet_IsOn()) {
        ImGui::TextUnformatted("This ends the game for every player.");
    }
    ImGui::Spacing();
    const bool keepPlaying = ImGui::Button("Keep playing", buttonSize);
    ImGui::SameLine();
    const bool confirmed = ImGui::Button(sAskReset ? "Reset" : "Quit", buttonSize);
    if (keepPlaying || confirmed) {
        ImGui::CloseCurrentPopup();
        SPDLOG_INFO("[VR] {} asked first; the answer: {}", sAskReset ? "Reset" : "Quit",
                    confirmed ? "yes" : "keep playing");
        if (confirmed) {
            ResetOrQuit(sAskReset);
        }
        VR::CloseMenu();
    }
    ImGui::EndPopup();
}

extern "C" void SaveState_Request(int what);
extern "C" bool SaveState_Have(void);

void DrawGameMenu() {
    if (UIWidgets::BeginMenu("Starship")) {
#ifdef VR_STANDALONE
        ImGui::TextDisabled(COOP_PRODUCT_NAME " " COOP_VERSION_LABEL ", on the headset itself");
        if (UIWidgets::MenuItem("Reset")) {
#elif defined(HANDHELD)
        ImGui::TextDisabled(COOP_PRODUCT_NAME " " COOP_VERSION_LABEL);
        if (UIWidgets::MenuItem("Back to the game")) {
            VR::CloseMenu();
        }
        // (a game together goes on with everybody's buttons: nobody can take it back to an earlier moment)
        ImGui::BeginDisabled((gGameState != GSTATE_PLAY) || CoopNet_IsOn());
        if (UIWidgets::MenuItem("Keep this moment")) {
            SaveState_Request(1);
            VR::CloseMenu();
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!SaveState_Have() || CoopNet_IsOn());
        if (UIWidgets::MenuItem("Go back to that moment")) {
            SaveState_Request(2);
            VR::CloseMenu();
        }
        ImGui::EndDisabled();
        if (UIWidgets::MenuItem("Reset")) {
#else
        if (UIWidgets::MenuItem("Reset", "F4")) {
#endif
            AskOrDo(true);
        }
#if !defined(__SWITCH__) && !defined(__WIIU__) && !defined(ON_DEVICE)

        if (UIWidgets::MenuItem("Toggle Fullscreen", "F11")) {
            Ship::Context::GetInstance()->GetWindow()->ToggleFullscreen();
        }
#endif

        if (UIWidgets::MenuItem("Quit")) {
            AskOrDo(false);
        }
        ImGui::EndMenu();
    }
}

// @vrcoop: the headset's settings (Starship-VR, RionRage's Steam Frame edition). The rest (post effects, lights, draw
// distance, fade-in, ground flicker fix) are the co-op game's own menus, the same for the headset and the monitor
#ifdef ENABLE_VR // (there's no VR on Linux)
#ifndef VR_STANDALONE
static const char* vrModes[] = { "Auto (when a headset is ready)", "Always", "Never" };
#endif

void DrawVRMenu() {
    if (UIWidgets::BeginMenu("VR")) {
#ifndef VR_STANDALONE
        UIWidgets::CVarCombobox("Start in VR", "gVR.Mode", vrModes, {
            .tooltip = "Auto: the game starts in the headset when one is ready, such as a Quest over Link, and on the "
                       "monitor otherwise. With SteamVR, only when that's already running. Always: starts SteamVR if "
                       "needed. Never: the monitor only (also --novr). Takes effect the next time the game starts",
            .defaultIndex = 0,
        });
        if (!VR::IsActive()) {
            ImGui::TextDisabled("No headset in use");
            ImGui::EndMenu();
            return;
        }
#endif
        UIWidgets::CVarSliderFloat("HUD size (m)", "gVR.ScreenHeight", 0.5f, 4.0f, 2.0f, {
            .format = "%.1f",
            .step = 0.1f,
        });
#ifdef VR_STANDALONE
        UIWidgets::CVarSliderInt("Refresh rate: %d Hz", "gVR.RefreshRate", 72, 120, 72, {
            .tooltip = "The closest rate the headset supports is used (72, 80, 90 or 120 Hz). Higher ones look "
                       "smoother if the headset keeps up with them, and use more of its battery",
        });
#else
        UIWidgets::CVarSliderInt("Refresh rate: %d Hz", "gVR.RefreshRate", 72, 144, 90, {
            .tooltip = "The closest rate the headset supports is used, on headsets that let games choose",
        });
#endif
        UIWidgets::CVarCheckbox("Keep horizon level", "gVR.LevelHorizon", {
            .tooltip = "Removes the camera roll while flying, which is more comfortable in VR",
            .defaultValue = true,
        });
        UIWidgets::CVarSliderInt("Cockpit glass opacity: %d", "gVR.CockpitOpacity", 0, 255, 38, {
#ifdef VR_STANDALONE
            .tooltip = "The cockpit view's glass",
#else
            .tooltip = "The cockpit view's glass in the headset (the monitor uses the one in Enhancements)",
#endif
        });
        UIWidgets::CVarSliderFloat("Resolution scale", "gVR.ResolutionScale", 0.5f, 1.5f, 1.0f, {
            .tooltip = "Takes effect after restarting the game",
            .format = "%.2f",
            .step = 0.05f,
        });
        ImGui::TextDisabled("Hold the left stick down to open this menu in the headset, click it to close");
        ImGui::TextDisabled("A: laser   B: bomb   Triggers: roll left / right");
        ImGui::TextDisabled("Right grip: boost   Left grip: brake   Right stick click: cockpit view");
#ifdef VR_STANDALONE
        ImGui::TextDisabled("X: call ROB   Y: everything stands still, for a picture, and goes on");
#else
        ImGui::TextDisabled("D-pad right (X or Y on controllers without a D-pad): call ROB");
#endif
#ifndef VR_STANDALONE
        ImGui::TextDisabled("The headset is Player 1; gamepads are Players 2 to 4");
#endif
        ImGui::EndMenu();
    }
}
#endif

#ifdef VR_STANDALONE
// @ar: the game in the player's own room
void DrawARMenu() {
    if (UIWidgets::BeginMenu("AR")) {
        UIWidgets::CVarCheckbox("Play in my room (AR)", "gVR.AR", {
            .tooltip = "You see your own room, and the game is in it: the flights through Corneria and Meteo as "
                       "miniatures at the height of a table, everything else behind a window. Off: the game is all "
                       "around you (VR). If you play together at one table, with printed markers on it, the miniature "
                       "stands at the same place for everybody who has it in AR",
            .disabled = !VR::HasRoom(),
            .disabledTooltip = "This headset can't show the room",
        });
        if (const std::string text = VR::TableText(); !text.empty()) {
            ImGui::Text("%s", text.c_str());
        }
        ImGui::TextDisabled("Moving the window or the miniature: pause the game or open this menu,");
        ImGui::TextDisabled("then hold a grip and move your hand. With both grips you change its size");
        UIWidgets::CVarSliderFloat("Size of the miniature", "gVR.ARSize", 0.3f, 3.0f, 1.0f, {
            .tooltip = "At 1.0 the Arwing is about 6 cm wide",
            .format = "%.2f",
            .step = 0.05f,
        });
        UIWidgets::CVarSliderFloat("Size of the window", "gVR.ARWindowSize", 0.3f, 3.0f, 1.0f, {
            .tooltip = "At 1.0 it's about 2 m wide",
            .format = "%.2f",
            .step = 0.05f,
        });
        UIWidgets::CVarCheckbox("Live view on a tablet", "gVR.ARLive", {
            .tooltip = "A tablet shows you and your room with the miniature in it, while you play. It needs the app "
                       "\"Starship Live View\", to be in the same Wi-Fi, and the four printed markers on the table. The "
                       "headset asks whether the game may use its cameras: they only look for the markers. While this is "
                       "on, other devices in the Wi-Fi can see the miniature, too (never your room)",
            .disabled = !VR::HasRoom(),
            .disabledTooltip = "This headset can't show the room",
        });
        ImGui::TextDisabled("%s", VR::LiveText().c_str());
        // (the live view doesn't need this while the headset's cameras find the markers)
        if (VR::OutsideUseful()) {
            if (UIWidgets::Button(VR::OutsideReady() ? "Pictures from outside: set up again"
                                                     : "Pictures from outside: set up", {
                .tooltip = "A phone or tablet beside the table takes the photo, the game draws the miniature as seen from "
                           "there, and a tool on a PC puts the two together. For that you show where both are",
                .disabled = !VR::HasRoom(),
                .disabledTooltip = "This headset can't show the room",
            })) {
                VR::SetUpOutside();
            }
            ImGui::TextDisabled("%s", VR::OutsideText());
        }
        if (UIWidgets::Button("Put both back", { .tooltip = "To where they are at first, in front of you: ahead is where "
                                                            "you looked when you last held the Meta button" })) {
            VR::PutRoomBack();
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        ImGui::EndMenu();
    }
}
#endif

static const char* hudAspects[] = {
    "Expand", "Custom", "Original (4:3)", "Widescreen (16:9)", "Nintendo 3DS (5:3)", "16:10 (8:5)", "Ultrawide (21:9)"
};

static const char* radioCommBox[] = {
    "Original", "Expand"
};

void DrawEnhancementsMenu() {
    if (UIWidgets::BeginMenu("Enhancements")) {

        if (UIWidgets::BeginMenu("Gameplay")) {
            UIWidgets::CVarCheckbox("No Level of Detail (LOD)", "gDisableLOD", {
                .tooltip = "Disable Level of Detail (LOD) to avoid models using lower poly versions at a distance",
                .defaultValue = true
            });
            UIWidgets::CVarCheckbox("Character heads inside Arwings at all times", "gTeamFaces", {
                .tooltip = "Character heads are displayed inside Arwings in all cutscenes",
                .defaultValue = true
            });
            UIWidgets::CVarCheckbox("Use red radio backgrounds for enemies.", "gEnemyRedRadio");
            UIWidgets::CVarCheckbox("Skippable level intro", "gSkipLevelIntro", {
                .tooltip = "Press START (the headset controller's menu button in VR) during a level's opening flight to "
                           "skip it, even on a fresh save. Off: as in the original, only after clearing that planet",
                .defaultValue = true
            });
#ifndef VR_STANDALONE // @quest: the monitor's; the headset's is in the VR menu
            UIWidgets::CVarSliderInt("Cockpit Glass Opacity: %d", "gCockpitOpacity", 0, 255, 120);
#endif
            

            ImGui::EndMenu();
        }
        
        if (UIWidgets::BeginMenu("Fixes")) {
            UIWidgets::CVarCheckbox("Macbeth: Level ending cutscene camera fix", "gMaCameraFix", {
                .tooltip = "Fixes a camera bug found in the code of the game"
            });

            UIWidgets::CVarCheckbox("Sector Z: Spawn all actors", "gSzActorFix", {
                .tooltip = "Fixes a bug found in Sector Z, where only 10 of 12 available actors are spawned, this causes two 'Space Junk Boxes' to be missing from the level."
            });

            ImGui::EndMenu();
        }

        if (UIWidgets::BeginMenu("Restoration")) {
            UIWidgets::CVarCheckbox("Sector Z: Missile cutscene bug", "gSzMissileBug", {
                .tooltip = "Restores the missile cutscene bug present in JP 1.0"
            });

            UIWidgets::CVarCheckbox("Beta: Restore beta bomb explosion", "gRestoreBetaBombExplosion", {
                .tooltip = "Restores the beta bomb explosion found inside the game"
            });

            UIWidgets::CVarCheckbox("Beta: Restore beta coin", "gRestoreBetaCoin", {
                .tooltip = "Restores the beta coin that got replaced with the gold ring"
            });

            UIWidgets::CVarCheckbox("Beta: Restore beta boost/brake gauge", "gRestoreBetaBoostGauge", {
                .tooltip = "Restores the beta boost gauge that was seen in some beta footage"
            });

            ImGui::EndMenu();
        }

        if (UIWidgets::BeginMenu("HUD")) {
            if (UIWidgets::CVarCombobox("Radio Communication Box", "gRadioCommBox.Selection", radioCommBox, 
            {
                .tooltip = "Which Aspect Ratio to use when drawing the Radio Communication Box",
                .defaultIndex = 0,
            })) {
                switch (CVarGetInteger("gRadioCommBox.Selection", 0)) {
                    case 0:
                        CVarSetInteger("gRadioCommBox.expand", 0);
                        break;
                    case 1:
                        CVarSetInteger("gRadioCommBox.expand", 1);
                        break;
                }
            }

            if (UIWidgets::CVarCombobox("HUD Aspect Ratio", "gHUDAspectRatio.Selection", hudAspects, 
            {
                .tooltip = "Which Aspect Ratio to use when drawing the HUD (Radar, gauges and radio messages)",
                .defaultIndex = 0,
            })) {
                CVarSetInteger("gHUDAspectRatio.Enabled", 1);
                switch (CVarGetInteger("gHUDAspectRatio.Selection", 0)) {
                    case 0:
                        CVarSetInteger("gHUDAspectRatio.Enabled", 0);
                        CVarSetInteger("gHUDAspectRatio.X", 0);
                        CVarSetInteger("gHUDAspectRatio.Y", 0);
                        break;
                    case 1:
                        if (CVarGetInteger("gHUDAspectRatio.X", 0) <= 0){
                            CVarSetInteger("gHUDAspectRatio.X", 1);
                        }
                        if (CVarGetInteger("gHUDAspectRatio.Y", 0) <= 0){
                            CVarSetInteger("gHUDAspectRatio.Y", 1);
                        }
                        break;
                    case 2:
                        CVarSetInteger("gHUDAspectRatio.X", 4);
                        CVarSetInteger("gHUDAspectRatio.Y", 3);
                        break;
                    case 3:
                        CVarSetInteger("gHUDAspectRatio.X", 16);
                        CVarSetInteger("gHUDAspectRatio.Y", 9);
                        break;
                    case 4:
                        CVarSetInteger("gHUDAspectRatio.X", 5);
                        CVarSetInteger("gHUDAspectRatio.Y", 3);
                        break;
                    case 5:
                        CVarSetInteger("gHUDAspectRatio.X", 8);
                        CVarSetInteger("gHUDAspectRatio.Y", 5);
                        break;
                    case 6:
                        CVarSetInteger("gHUDAspectRatio.X", 21);
                        CVarSetInteger("gHUDAspectRatio.Y", 9);
                        break;                    
                }
            }
            
            if (CVarGetInteger("gHUDAspectRatio.Selection", 0) == 1)
            {
                UIWidgets::CVarSliderInt("Horizontal: %d", "gHUDAspectRatio.X", 1, 100, 1);
                UIWidgets::CVarSliderInt("Vertical: %d", "gHUDAspectRatio.Y", 1, 100, 1);
            }

            ImGui::Dummy(ImVec2(ImGui::CalcTextSize("Nintendo 3DS (5:3)").x + 35, 0.0f));
            ImGui::EndMenu();
        }

        if (UIWidgets::BeginMenu("Accessibility")) { 
            UIWidgets::CVarCheckbox("Disable Gorgon (Area 6 boss) screen flashes", "gDisableGorgonFlash", {
                .tooltip = "Gorgon flashes the screen repeatedly when firing its beam or when teleporting, which causes eye pain for some players and may be harmful to those with photosensitivity.",
                .defaultValue = false
            });
            UIWidgets::CVarCheckbox("Add outline to Arwing and Wolfen in radar", "gFighterOutlines", {
                .tooltip = "Increases visibility of ships in the radar.",
                .defaultValue = false
            });
            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }
}

// @coop: split-screen co-op settings
static const char* coopLayouts[] = {
    "Side by side (4:3)",
    "Over and under (widescreen)",
    "Over and under (16:9 each)",
    "Separate window for Player 2 (16:9 each)",
    "Side by side (16:9 each)",
};
static const char* coopPlayerCounts[] = { "2 players", "3 players", "4 players" };
static const char* coopLayouts3[] = {
    "One window (P1 on top 16:9, P2 + P3 below 4:3)",
    "Three windows (one per player, 16:9)",
    "Two windows (P1 + P2 side by side 4:3, P3 alone 16:9)",
};
static const char* coopLayouts4[] = {
    "One window (2x2 grid, 16:9 each)",
    "Four windows (one per player, 16:9)",
    "Two windows (two players side by side 4:3 in each)",
};
static const char* coopEnemyHealth[] = { "Normal", "Double (2x)", "Triple (3x)", "Quadruple (4x)" };

// @coop: post effects, all hand-tweakable. They run on the 3D scene before the HUD is drawn (scanlines go over the
// whole picture). DirectX 11 only.
struct PfxFloat {
    const char* cvar;
    float def;
};
static const PfxFloat sPfxFloats[] = {
    { "gPfxBloomStrength", 0.6f },  { "gPfxBloomFalloff", 0.5f },     { "gPfxBloomThreshold", 0.6f },
    { "gPfxSmoothAmount", 0.75f },  { "gPfxSharpenAmount", 0.3f },    { "gPfxExposure", 0.0f },
    { "gPfxContrast", 1.0f },       { "gPfxSaturation", 1.0f },       { "gPfxVibrance", 0.0f },
    { "gPfxTemperature", 0.0f },    { "gPfxTint", 0.0f },             { "gPfxGamma", 1.0f },
    { "gPfxVignetteStrength", 0.35f }, { "gPfxVignetteSize", 0.5f },  { "gPfxVignetteSoftness", 0.5f },
    { "gPfxGrainStrength", 0.05f }, { "gPfxGrainSize", 1.5f },        { "gPfxScanlineStrength", 0.35f },
    { "gPfxScanlineMask", 0.0f },      { "gPfxAORadius", 80.0f },       { "gPfxAOStrength", 1.0f },
    { "gPfxShadowStrength", 0.6f },    { "gPfxShadowLength", 600.0f },  { "gPfxShadowSoftness", 0.5f },
    { "gPfxShadowThickness", 250.0f }, { "gPfxLightFade", 0.3f }, { "gPfxLightMaster", 1.0f }, { "gPfxLightContrast", 1.0f }, { "gPfxLBossFade", 4.0f },
    { "gPfxHighlights", 0.0f },
    // Selective bloom: each kind of surface's share of the bloom (keep in step with gfx_postfx_handler_custom)
    { "gPfxBloomSky", 0.3f },      { "gPfxBloomGround", 0.6f },     { "gPfxBloomHull", 0.35f },
    { "gPfxBloomLit", 0.5f },      { "gPfxBloomUnlit", 1.0f },      { "gPfxBloomGlow", 1.0f },
};
static const char* sPfxToggles[] = { "gPfxBloom",     "gPfxSmooth", "gPfxSharpen", "gPfxGrade",
                                     "gPfxVignette",  "gPfxGrain",  "gPfxScanlines", "gPfxAO",
                                     "gPfxAODebug",   "gPfxAOOnly",    "gPfxAOMode", "gPfxLights", "gPfxAOFull" };
// Light from shots and blasts: colour, brightness and spread (reach, in game units) for each kind. Keep in step with
// kPfxLightKinds in libultraship's gfx_direct3d11.cpp
struct PfxLightDef {
    const char* key;
    const char* title;
    const char* tooltip;
    float r, g, b, bright, spread;
    float maxBright, maxSpread; // slider ranges
    const char* group;          // heading shown before this one (or null)
    const char* ownColour;      // the game picks the colour (described here); null: a colour picker
};
static const PfxLightDef sPfxLightDefs[] = {
    { "Laser", "Player lasers", "Every player's lasers. Each lights things in the same colour as that player's shots: "
      "in co-op their engine colour, in single player green (purple with the hyper laser)", 0.35f, 1.0f, 0.45f, 1.5f, 300.0f, 20.0f, 4000.0f, "Shots",
      "each player's shot colour" },
    { "Charge", "Charge shots", "A charge shot on its way, in its player's shot colour", 0.35f, 1.0f, 0.45f, 2.4f,
      300.0f, 30.0f, 4000.0f, nullptr, "each player's shot colour" },
    { "ChargeBurst", "Charge shot bursts", "A charge shot bursting: grows with the burst, then fades with it, in its "
      "player's shot colour", 0.35f, 1.0f, 0.45f, 3.0f, 700.0f, 30.0f, 10000.0f, nullptr,
      "each player's shot colour" },
    { "Enemy", "Enemy shots", "Enemy lasers and plasma", 1.0f, 0.35f, 0.25f, 1.5f, 300.0f, 20.0f, 4000.0f, nullptr,
      nullptr },
    { "Bomb", "Bomb (flying)", "A bomb on its way", 1.0f, 0.45f, 0.35f, 3.0f, 500.0f, 50.0f, 10000.0f, "Bombs",
      nullptr },
    { "Blast", "Bomb blast", "A bomb going off: grows with the blast, then fades with it", 1.0f, 0.75f, 0.45f,
      10.0f, 3000.0f, 50.0f, 10000.0f, nullptr, "light orange, then light blue, then blue" },
    { "Explosion", "Explosions", "Enemies and bosses blowing up", 1.0f, 0.6f, 0.3f, 3.0f, 700.0f, 30.0f, 6000.0f,
      "Explosions", nullptr },
    { "Boss", "Boss explosions", "The huge explosion when a boss is destroyed: a blinding flash and a shockwave "
      "sweeping over the ground while the spheres burst, fireballs circling them, cooling to embers that keep glowing "
      "after the spheres are gone (Boss explosion fade). It lasts as long as the spheres do", 1.0f, 0.8f, 0.55f,
      20.0f, 8000.0f, 80.0f, 30000.0f, nullptr, "the explosion's own colours, from its texture" },
    { "Booster", "Boosters", "Every player's engines: brighter while boosting, dimmer while braking", 0.35f, 0.55f,
      1.0f, 1.0f, 250.0f, 20.0f, 3000.0f, "Ships and rings", "each player's engine colour" },
    { "Ring", "Rings", "Gold rings glow yellow, silver rings white, with a little flicker", 1.0f, 0.82f, 0.3f, 1.0f,
      300.0f, 20.0f, 3000.0f, nullptr, "yellow for gold, white for silver" },
};
static void PfxLightCVar(char* out, size_t size, const char* key, const char* what) {
    snprintf(out, size, "gPfxL%s%s", key, what);
}

static void PfxResetAll() {
    for (auto& f : sPfxFloats) {
        CVarSetFloat(f.cvar, f.def);
    }
    for (auto t : sPfxToggles) {
        CVarSetInteger(t, 0);
    }
    for (auto& l : sPfxLightDefs) {
        char n[48];
        const char* what[] = { "R", "G", "B", "Bright", "Spread" };
        const float def[] = { l.r, l.g, l.b, l.bright, l.spread };
        for (int i = 0; i < 5; i++) {
            PfxLightCVar(n, sizeof(n), l.key, what[i]);
            CVarSetFloat(n, def[i]);
        }
    }
    CVarSetInteger("gPfxScanlineCount", 240);
    CVarSetInteger("gPfxBloomMask", 1);
}

// "Recommended look": bloom, smoothing, sharpening, gentle grading, HBAO and dynamic lights. The AO and light
// values are RionRage's tuning (19 Dec 2026); everything not listed is at its normal default
static void PfxRecommendedLook() {
    static const char* sOn[] = { "gPostFx", "gPfxBloom", "gPfxSmooth", "gPfxSharpen",
                                 "gPfxGrade", "gPfxAO",   "gPfxLights", "gPfxAOFull" };
    static const struct {
        const char* cvar;
        float value;
    } sValues[] = {
        { "gPfxContrast", 1.05f },           { "gPfxVibrance", 0.2f },
        // Ambient occlusion
        { "gPfxAORadius", 80.0f },           { "gPfxAOStrength", 1.44f },
        // Lights from shots, bombs, explosions and engines
        { "gPfxLLaserBright", 5.47f },       { "gPfxLLaserSpread", 550.0f },     { "gPfxLEnemyBright", 4.09f },
        { "gPfxLEnemySpread", 523.0f },      { "gPfxLBombR", 0.35f },            { "gPfxLBombG", 0.78f },
        { "gPfxLBombB", 1.0f },              { "gPfxLBombBright", 3.49f },       { "gPfxLBombSpread", 1752.0f },
        { "gPfxLBlastBright", 16.83f },      { "gPfxLBlastSpread", 10000.0f },   { "gPfxLExplosionR", 1.0f },
        { "gPfxLExplosionG", 0.74f },        { "gPfxLExplosionB", 0.3f },        { "gPfxLExplosionBright", 6.76f },
        { "gPfxLExplosionSpread", 2674.0f }, { "gPfxLBoosterBright", 6.54f },
        // Charge shots as they looked when they shared the laser and explosion lights
        { "gPfxLChargeBright", 8.75f },      { "gPfxLChargeSpread", 550.0f },    { "gPfxLChargeBurstBright", 6.76f },
        { "gPfxLChargeBurstSpread", 2674.0f },
    };
    PfxResetAll();
    for (auto c : sOn) {
        CVarSetInteger(c, 1);
    }
    CVarSetInteger("gPfxAOMode", 1); // HBAO
    for (auto& v : sValues) {
        CVarSetFloat(v.cvar, v.value);
    }
}

// For the test pilots (CoopTest.c): as if someone had pressed the menu's "Recommended lights"
extern "C" void PfxRecommendedLights(void) {
    PfxRecommendedLook();
}

static void PfxHeading(const char* text) {
    UIWidgets::PaddedSeparator();
    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s", text);
}

static void PfxSlider(const char* label, const char* cvar, float min, float max, float def, bool on,
                      const char* tooltip, const char* format = "%.2f") {
    UIWidgets::CVarSliderFloat(label, cvar, min, max, def, {
        .tooltip = tooltip,
        .disabled = !on,
        .disabledTooltip = "Turn this effect on first",
        .format = format,
    });
}

static void DrawPfxLights() {
    PfxHeading("Lights from shots and blasts");
    UIWidgets::CVarCheckbox("Dynamic lights", "gPfxLights",
                            { .tooltip = "Lasers, bombs and explosions light up the ground, walls and ships "
                                         "around them. Pause the game to tune them" });
    const bool on = CVarGetInteger("gPfxLights", 0) != 0;
    PfxSlider("Fade time", "gPfxLightFade", 0.0f, 1.5f, 0.3f, on,
              "Seconds a light takes to fade out after its shot or blast is gone", "%.2f s");
    PfxSlider("Light brightness (all)", "gPfxLightMaster", 0.0f, 3.0f, 1.0f, on,
              "Scales the brightness of every light below at once: 1 keeps them as set, 0.5 halves them all, 2 "
              "doubles them", "%.2fx");
    PfxSlider("Light contrast", "gPfxLightContrast", 0.0f, 3.0f, 1.0f, on,
              "How much the lights favour the bright parts of a texture. 1: light brightens each texel's own "
              "colour, so dark parts stay darker. Lower: the light is laid on evenly, dark parts as much as "
              "bright ones (flatter; 0 can wash textures out). Higher: dark parts get even less light, so it "
              "picks out the texture's bright detail", "%.2f");
    for (auto& l : sPfxLightDefs) {
        char n[48];
        float col[3];
        const char* rgb[] = { "R", "G", "B" };
        const float def[] = { l.r, l.g, l.b };
        ImGui::PushID(l.key);
        if (l.group != nullptr) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.4f, on ? 1.0f : 0.5f), "-- %s --", l.group);
        }
        ImGui::BeginDisabled(!on);
        ImGui::Text("%s", l.title);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", l.tooltip);
        }
        for (int i = 0; i < 3; i++) {
            PfxLightCVar(n, sizeof(n), l.key, rgb[i]);
            col[i] = CVarGetFloat(n, def[i]);
        }
        if (l.ownColour != nullptr) {
            ImGui::TextDisabled("Colour: %s", l.ownColour);
        } else if (ImGui::ColorEdit3("Colour", col, ImGuiColorEditFlags_NoInputs)) {
            for (int i = 0; i < 3; i++) {
                PfxLightCVar(n, sizeof(n), l.key, rgb[i]);
                CVarSetFloat(n, col[i]);
            }
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        ImGui::EndDisabled();
        PfxLightCVar(n, sizeof(n), l.key, "Bright");
        PfxSlider("Brightness", n, 0.0f, l.maxBright, l.bright, on, "How strong the light is");
        PfxLightCVar(n, sizeof(n), l.key, "Spread");
        PfxSlider("Spread", n, 20.0f, l.maxSpread, l.spread, on,
                  "How far the light reaches, in game units (an Arwing is about 100)", "%.0f");
        if (strcmp(l.key, "Boss") == 0) {
            PfxSlider("Boss explosion fade", "gPfxLBossFade", 0.0f, 15.0f, 4.0f, on,
                      "Seconds the boss explosion's light takes to fade out after the fireball is gone", "%.1f s");
        }
        ImGui::PopID();
    }
}

#ifdef ON_DEVICE
// @quest: of the post effects, OpenGL ES has the lights only
void DrawPostFxMenu() {
    if (UIWidgets::BeginMenu("Lights")) {
        ImGui::Dummy(ImVec2(300, 0.0f));
        if (UIWidgets::Button("Recommended lights", { .tooltip = "Lights from shots, bombs, explosions and engines, "
                                                                 "with RionRage's settings" })) {
            PfxRecommendedLook();
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        if (UIWidgets::Button("Reset all to defaults", { .tooltip = "No lights, and every slider back to its "
                                                                    "default" })) {
            PfxResetAll();
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        DrawPfxLights();
        ImGui::EndMenu();
    }
}
#else
void DrawPostFxMenu() {
    if (UIWidgets::BeginMenu("Post Effects")) {
        ImGui::Dummy(ImVec2(300, 0.0f));
        UIWidgets::CVarCheckbox("Post effects", "gPostFx", {
                .tooltip = "Turns all the effects below on or off at once. In a level they're drawn on the 3D scene "
                           "only, so the HUD stays crisp (scanlines cover the whole picture). On the title, map and "
                           "menus only colour grading, vignette, grain and scanlines apply. DirectX 11 only.",
            });
        const bool master = CVarGetInteger("gPostFx", 0) != 0;
        if (UIWidgets::Button("Recommended look", { .tooltip = "Bloom, smoothing, sharpening, gentle colour grading, "
                                                               "ambient occlusion (HBAO) and lights from shots, bombs, "
                                                               "explosions and engines" })) {
            PfxRecommendedLook();
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        if (UIWidgets::Button("Reset all to defaults", { .tooltip = "Every effect off, every slider back to its "
                                                                    "default" })) {
            PfxResetAll();
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        if (!master) {
            ImGui::TextDisabled("Tick \"Post effects\" to see the effects below");
        }

        PfxHeading("Bloom");
        UIWidgets::CVarCheckbox("Bloom", "gPfxBloom", { .tooltip = "Lasers, explosions, engines and the sun glow" });
        bool on = CVarGetInteger("gPfxBloom", 0) != 0;
        PfxSlider("Bloom strength", "gPfxBloomStrength", 0.0f, 2.0f, 0.6f, on, "How bright the glow is");
        PfxSlider("Bloom falloff", "gPfxBloomFalloff", 0.0f, 1.0f, 0.5f, on,
                  "How quickly the glow fades: low spreads it wide and soft, high keeps it tight around bright "
                  "things");
        PfxSlider("Bloom threshold", "gPfxBloomThreshold", 0.0f, 1.0f, 0.6f, on,
                  "How bright something must be to glow. Lower makes more of the picture glow");
        if (ImGui::TreeNode("Bloom per material")) {
            ImGui::BeginDisabled(!on);
            UIWidgets::CVarCheckbox("Bloom per material", "gPfxBloomMask",
                                    { .tooltip = "Bright surfaces (clouds, ship hulls, the Great Fox) glow less than "
                                                 "real light sources. Only the glow changes: surfaces keep their "
                                                 "own brightness and colour",
                                      .defaultValue = true });
            ImGui::EndDisabled();
            const bool mask = on && CVarGetInteger("gPfxBloomMask", 1);
            ImGui::TextDisabled("How much of each one's brightness glows (1 = all of it)");
            PfxSlider("Sky and clouds", "gPfxBloomSky", 0.0f, 1.0f, 0.3f, mask,
                      "Sky backdrops and cloud layers");
            PfxSlider("Ground", "gPfxBloomGround", 0.0f, 1.0f, 0.6f, mask, "Planet and base surfaces");
            PfxSlider("Ship hulls", "gPfxBloomHull", 0.0f, 1.0f, 0.35f, mask,
                      "The players' ships and the Great Fox (not their engines or lasers)");
            PfxSlider("Other lit surfaces", "gPfxBloomLit", 0.0f, 1.0f, 0.5f, mask,
                      "Enemies, buildings and anything else shaded by the sun");
            PfxSlider("Unlit things", "gPfxBloomUnlit", 0.0f, 1.0f, 1.0f, mask,
                      "Things not shaded by the sun: most glows, lights, the sun, stars and effects");
            PfxSlider("Lasers and explosions", "gPfxBloomGlow", 0.0f, 1.0f, 1.0f, mask,
                      "Every laser, bomb, enemy shot and explosion");
            ImGui::TreePop();
        }

        PfxHeading("Ambient occlusion");
        UIWidgets::CVarCheckbox("Ambient occlusion", "gPfxAO",
                                { .tooltip = "Soft shading where surfaces meet: in canyons, under ships, around "
                                             "buildings. Uses the depth of the 3D scene" });
        on = CVarGetInteger("gPfxAO", 0) != 0;
        {
            ImGui::BeginDisabled(!on);
            int mode = CVarGetInteger("gPfxAOMode", 0);
            ImGui::Text("Type:");
            ImGui::SameLine();
            if (ImGui::RadioButton("SSAO", mode == 0)) {
                CVarSetInteger("gPfxAOMode", 0);
                Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Classic screen-space AO: softer, cheaper");
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("HBAO", mode == 1)) {
                CVarSetInteger("gPfxAOMode", 1);
                Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Horizon-based AO: more accurate in corners and under things, fewer halos");
            }
            ImGui::EndDisabled();
        }
        PfxSlider("AO strength", "gPfxAOStrength", 0.0f, 3.0f, 1.0f, on, "How dark the shading gets");
        PfxSlider("AO radius", "gPfxAORadius", 10.0f, 400.0f, 80.0f, on,
                  "How far the shading reaches, in game units (an Arwing is about 100)", "%.0f");
        UIWidgets::CVarCheckbox("Full-resolution AO", "gPfxAOFull",
                                { .tooltip = "Works out the shading for every pixel. Off (the default) does it at half "
                                             "resolution, which looks almost the same and is about four times faster",
                                  .disabled = !on,
                                  .disabledTooltip = "Turn ambient occlusion on first" });
        UIWidgets::CVarCheckbox("Show AO only", "gPfxAOOnly",
                                { .tooltip = "Shows just the ambient occlusion in grey. Turn it off to play",
                                  .disabled = !on,
                                  .disabledTooltip = "Turn ambient occlusion on first" });

        DrawPfxLights();

        PfxHeading("Smoothing and sharpening");
        UIWidgets::CVarCheckbox("Smoothing (FXAA)", "gPfxSmooth",
                                { .tooltip = "Softens jagged edges. Cheap; works with or without MSAA" });
        on = CVarGetInteger("gPfxSmooth", 0) != 0;
        PfxSlider("Smoothing amount", "gPfxSmoothAmount", 0.0f, 1.0f, 0.75f, on, "How much edges are smoothed");
        UIWidgets::CVarCheckbox("Sharpening", "gPfxSharpen",
                                { .tooltip = "Crisper textures and edges, without bright or dark halos" });
        on = CVarGetInteger("gPfxSharpen", 0) != 0;
        PfxSlider("Sharpen amount", "gPfxSharpenAmount", 0.0f, 1.0f, 0.3f, on, "How strong the sharpening is");

        PfxHeading("Colour grading");
        UIWidgets::CVarCheckbox("Colour grading", "gPfxGrade", { .tooltip = "Brightness, contrast and colour" });
        on = CVarGetInteger("gPfxGrade", 0) != 0;
        PfxSlider("Exposure", "gPfxExposure", -2.0f, 2.0f, 0.0f, on, "Overall brightness, in stops");
        PfxSlider("Contrast", "gPfxContrast", 0.5f, 1.5f, 1.0f, on, "1 = unchanged");
        PfxSlider("Highlight protection", "gPfxHighlights", 0.0f, 1.0f, 0.0f, true,
                  "Keeps bright things (clouds, sprites, explosions) from blowing out to flat white: their brightest "
                  "parts roll off smoothly instead of clipping. Raise it if clouds lose their detail. Works even with "
                  "Colour grading off");
        PfxSlider("Saturation", "gPfxSaturation", 0.0f, 2.0f, 1.0f, on, "Colour strength. 0 = black and white");
        PfxSlider("Vibrance", "gPfxVibrance", -1.0f, 1.0f, 0.0f, on,
                  "Like saturation, but mostly boosts dull colours and leaves strong ones alone");
        PfxSlider("Temperature", "gPfxTemperature", -1.0f, 1.0f, 0.0f, on, "Cooler (blue) or warmer (orange)");
        PfxSlider("Tint", "gPfxTint", -1.0f, 1.0f, 0.0f, on, "Magenta or green");
        PfxSlider("Gamma", "gPfxGamma", 0.5f, 2.0f, 1.0f, on, "Above 1 lifts the shadows and midtones");

        PfxHeading("Vignette");
        UIWidgets::CVarCheckbox("Vignette", "gPfxVignette", { .tooltip = "Darkens the edges of the picture" });
        on = CVarGetInteger("gPfxVignette", 0) != 0;
        PfxSlider("Vignette strength", "gPfxVignetteStrength", 0.0f, 1.0f, 0.35f, on, "How dark the edges get");
        PfxSlider("Vignette size", "gPfxVignetteSize", 0.0f, 1.0f, 0.5f, on,
                  "How far from the middle the darkening starts");
        PfxSlider("Vignette softness", "gPfxVignetteSoftness", 0.0f, 1.0f, 0.5f, on, "How gradual the edge is");

        PfxHeading("Film grain");
        UIWidgets::CVarCheckbox("Film grain", "gPfxGrain", { .tooltip = "Moving noise, like film" });
        on = CVarGetInteger("gPfxGrain", 0) != 0;
        PfxSlider("Grain strength", "gPfxGrainStrength", 0.0f, 0.3f, 0.05f, on, "How visible the grain is", "%.3f");
        PfxSlider("Grain size", "gPfxGrainSize", 1.0f, 4.0f, 1.5f, on, "Size of the grain specks");

        PfxHeading("Scanlines (test)");
        UIWidgets::CVarCheckbox("Scanlines", "gPfxScanlines",
                                { .tooltip = "Old-TV lines over the whole picture, HUD included" });
        on = CVarGetInteger("gPfxScanlines", 0) != 0;
        PfxSlider("Scanline strength", "gPfxScanlineStrength", 0.0f, 1.0f, 0.35f, on, "How dark the gaps are");
        UIWidgets::CVarSliderInt("Scanline count", "gPfxScanlineCount", 120, 1080, 240, {
                .tooltip = "Lines from top to bottom. 240 is what the N64 drew",
                .disabled = !on,
                .disabledTooltip = "Turn this effect on first",
            });
        PfxSlider("RGB mask", "gPfxScanlineMask", 0.0f, 1.0f, 0.0f, on,
                  "Red, green and blue stripes like a CRT's shadow mask. Best at high resolutions");

        UIWidgets::PaddedSeparator();
        ImGui::TextDisabled("N64-style texture filtering: Graphics > Texture Filter");
        ImGui::TextDisabled("(Three-Point is the N64's own; it's the default)");

        ImGui::EndMenu();
    }
}
#endif

// @lan: playing together, everybody with a copy of the game (src/port/net/CoopNet.h)
static void DrawNetMenu() {
    if (!UIWidgets::BeginMenu("Play over the network")) {
        return;
    }
    ImGui::Dummy(ImVec2(330, 0.0f));
    const Net::View net = Net::Look();
    auto players = [&] {
        for (size_t i = 0; i < net.players.size(); i++) {
            ImGui::BulletText("Player %d: %s%s", (int)i + 1, net.players[i].c_str(), ((int)i == net.me) ? " (you)" : "");
        }
    };
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 330.0f);
    const bool headset = VR::IsActive();
    {
        switch (net.state) {
            case Net::State::Off:
                ImGui::TextWrapped(headset ? "You in the headset, a friend at a PC: each of you sees only your own view. Both need "
                                             "this version of the game and the same ROM, and have to be in the same home "
                                             "network. (Two headsets don't work together yet)"
                                           : "Everybody plays on a device of their own and sees only their own view. All of them "
                                             "need this version of the game and the same ROM, and have to be in the same home "
                                             "network. Whoever wears a headset has to be the one who waits.");
                UIWidgets::Spacer(0);
                if (ImGui::Button("Wait for friends")) {
                    Net::Host();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("You are Player 1. Your settings and cheats count for everybody, as they are at the start,\n"
                                      "and so does your save file. Windows may ask whether the game may be reached from\n"
                                      "your network: allow it.");
                }
                if (!headset) { // (in the headset one is always Player 1)
                    ImGui::SameLine();
                    if (ImGui::Button("Look for a friend's game")) {
                        Net::Search();
                    }
                }
                if (!net.note.empty()) {
                    UIWidgets::Spacer(0);
                    ImGui::TextWrapped("%s", net.note.c_str());
                }
                break;
            case Net::State::Hosting:
#ifdef HANDHELD
                ImGui::TextWrapped("Waiting for friends. They open \"Play over the network\" too (on a PC it's in the Co-op menu) and "
                                   "choose \"Look for a friend's game\".");
#else
                ImGui::TextWrapped("Waiting for friends. On their PC they open Co-op, Play over the network, and choose "
                                   "\"Look for a friend's game\".");
#endif
                players();
                if (!net.own.empty()) {
                    ImGui::TextDisabled("Your address, if they don't find you:");
                    // (a PC can have several, and usually only the first one is in the home network)
                    for (size_t i = 0; i < std::min<size_t>(net.own.size(), 4); i++) {
                        ImGui::TextDisabled("  %s%s", (i > 0) ? "or " : "", net.own[i].c_str());
                    }
                }
                UIWidgets::Spacer(0);
                ImGui::BeginDisabled(net.players.size() < 2);
                if (ImGui::Button("Start together")) {
                    Net::Begin();
                    VR::CloseMenu();
                }
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip("Everybody goes to the title screen, and from there on you're in the same game.");
                }
                ImGui::SameLine();
                if (ImGui::Button("Stop")) {
                    Net::Leave();
                }
                break;
            case Net::State::Looking: {
#ifndef HANDHELD
                static char sAddress[40] = "";
#endif
                if (net.found.empty()) {
                    ImGui::TextWrapped("Looking for games in your network...");
                    if (net.looksFor > 8.0) {
                        ImGui::TextWrapped("Nothing yet? Your friend's game has to be waiting, in the same network, and the "
                                           "firewall there has to let it through (UDP port 47300).");
                    }
                }
                for (const Net::Found& game : net.found) {
                    const std::string label = "Join " + game.name + "##" + game.address;
                    ImGui::BeginDisabled(!game.why.empty());
                    if (ImGui::Button(label.c_str())) {
                        Net::Join(game.address);
                    }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s", game.why.empty() ? (std::to_string(game.players) + " of 4 players").c_str()
                                                               : game.why.c_str());
                }
                UIWidgets::Spacer(0);
#ifdef HANDHELD
                if (ImGui::Button("Type its address")) {
                    Handheld::AskText("The address of your friend's game", "192.168.", [](const std::string& address) {
                        if (!address.empty()) {
                            Net::Join(address);
                        }
                    });
                }
#else
                ImGui::SetNextItemWidth(170.0f);
                ImGui::InputTextWithHint("##address", "or its address: 192.168...", sAddress, sizeof(sAddress));
                ImGui::SameLine();
                if (ImGui::Button("Join")) {
                    Net::Join(sAddress);
                }
#endif
                if (ImGui::Button("Stop")) {
                    Net::Leave();
                }
                break;
            }
            case Net::State::Joining:
                ImGui::TextWrapped("Connecting...");
                if (ImGui::Button("Stop")) {
                    Net::Leave();
                }
                break;
            case Net::State::Joined:
                ImGui::TextWrapped("You're in. %s starts the game.", net.players.empty() ? "Your friend" : net.players[0].c_str());
                players();
                if (ImGui::Button("Leave")) {
                    Net::Leave();
                }
                break;
            case Net::State::Playing:
                players();
                ImGui::TextDisabled("Waited %.1f %% of the last seconds. Buttons take %d ms longer than alone", net.waited,
                                    net.stepsLate * 33);
                if (ImGui::Button("Leave the game together")) {
                    Net::Leave();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("It ends for everybody.");
                }
                break;
        }
    }
    ImGui::PopTextWrapPos();
    ImGui::EndMenu();
}

#ifndef ON_DEVICE // @quest: 3D TVs, players on a monitor, the updater and save states are the PC's
static const char* stereoFormats[] = { "Side by side", "Top and bottom" };

// Two players' screen layout: in the Co-op menu, and in the 3D menu
static void CoopLayoutCombo(const char* label) {
    UIWidgets::CVarCombobox(label, "gCoopLayout", coopLayouts, {
            .tooltip = "Side by side (4:3): two 4:3 screens next to each other.\n"
                       "Over and under (widescreen): Player 1 on top, Player 2 below, each as wide as the "
                       "window.\n"
                       "Over and under (16:9 each): Player 1 on top, Player 2 below, each a 16:9 picture, "
                       "centered with black bars at the sides.\n"
                       "Separate window: Player 1 stays in this window and Player 2 gets a window of its own "
                       "that you can drag to another monitor. Both are 16:9. Double-click the Player 2 window "
                       "(or press F11 in it) for full screen; closing it goes back to side by side. "
                       "DirectX only.\n"
                       "Side by side (16:9 each): two 16:9 pictures next to each other, with black bars above and "
                       "below.",
            .defaultIndex = 0,
        });
}

void DrawStereoMenu() {
    if (UIWidgets::BeginMenu("3D")) {
        ImGui::Dummy(ImVec2(300, 0.0f));
        UIWidgets::CVarCheckbox("Stereo 3D", "gStereo3D", {
                .tooltip = "For 3D TVs and projectors: draws the game once for each eye and packs both into one "
                           "picture. Put the game in full screen, then switch your TV to the same 3D format with its "
                           "remote. This menu shows in both halves; the mouse works in either. For two players, the "
                           "over and under layouts suit 3D best (pick one below). DirectX 11 only, and it takes "
                           "about twice the work to draw."
            });
        const bool on = CVarGetInteger("gStereo3D", 0) != 0;
        UIWidgets::CVarCombobox("3D format", "gStereoFormat", stereoFormats, {
                .tooltip = "Match it to your TV's 3D mode. Side by side suits active glasses (powered, they need "
                           "charging). Top and bottom suits passive glasses (light, like in a cinema).",
                .defaultIndex = 0,
            });
        UIWidgets::CVarCheckbox("Swap eyes", "gStereoSwap",
                                { .tooltip = "Tick this if near things look far away and far things look near" });
        if (CVarGetInteger("gCoopPlayers", 2) == 2) {
            CoopLayoutCombo("Two-player screens");
        }
        UIWidgets::Spacer(0);
        const char* strengthTip = "How deep the picture goes. Turn it down if your eyes get tired or far things look "
                                  "doubled";
        PfxSlider("Flying: 3D strength", "gStereoStrength", 0.0f, 1.0f, 0.4f, on, strengthTip);
        PfxSlider("Flying: screen distance", "gStereoScreen", 0.3f, 3.0f, 1.0f, on,
                  "What sits right at the screen. 1 is your own ship. Lower: everything goes deeper into the TV. "
                  "Higher: your ship and nearby things come out of it");
        PfxSlider("Cockpit: 3D strength", "gStereoCockpitStrength", 0.0f, 1.0f, 0.4f, on, strengthTip);
        PfxSlider("Cockpit: screen distance", "gStereoCockpitScreen", 0.3f, 3.0f, 1.0f, on,
                  "What sits right at the screen. At 1 nearly everything outside is behind the cockpit's frame. "
                  "Higher: near things come out of the screen");
        PfxSlider("Cutscenes: 3D strength", "gStereoCutsceneStrength", 0.0f, 1.0f, 0.25f, on, strengthTip);
        PfxSlider("Cutscenes: screen distance", "gStereoCutsceneScreen", 0.3f, 3.0f, 1.0f, on,
                  "What sits right at the screen. 1 is what the camera looks at. Lower: everything goes deeper into "
                  "the TV. Higher: more of it comes out");
        UIWidgets::Spacer(0);
        PfxSlider("HUD depth", "gStereoHud", 0.5f, 3.0f, 0.8f, on,
                  "Where the shield, bombs, radio and other displays float. 1 is at the screen, lower in front of it, "
                  "higher behind it");
        UIWidgets::CVarCombobox("Ground flicker fix", "gZFightingMode", groundFlickerModes, {
                .tooltip = "Keeps flat details on the ground (roads, markings) from flickering against it. On by "
                           "itself in 3D",
                .defaultIndex = on ? 1u : 0u,
            });
        if (UIWidgets::Button("Recommended 3D settings", { .tooltip = "Puts the sliders above back" })) {
            for (const char* name : { "gStereoStrength", "gStereoScreen", "gStereoCockpitStrength",
                                      "gStereoCockpitScreen", "gStereoCutsceneStrength", "gStereoCutsceneScreen",
                                      "gStereoHud", "gZFightingMode" }) {
                CVarClear(name);
            }
            Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        UIWidgets::Spacer(0);
        ImGui::TextDisabled("Post effects work in 3D. Menus and the map stay at the screen");
        ImGui::TextDisabled("Extra player windows (separate monitors) aren't in 3D");
        ImGui::EndMenu();
    }
}

void DrawCoopMenu() {
    if (UIWidgets::BeginMenu("Co-op")) {
        ImGui::Dummy(ImVec2(260, 0.0f));
        ImGui::Text(COOP_PRODUCT_NAME);
        ImGui::TextDisabled(COOP_VERSION_LABEL " - modded by RionRage");
        UIWidgets::Spacer(0);
        DrawNetMenu();
        UIWidgets::Spacer(0);
        if (UIWidgets::CVarCheckbox("Split-screen co-op", "gCoopSplitscreen", {
                .tooltip = "Up to 3 friends fly the campaign with you, each on their own screen. Falco, Slippy "
                           "and Peppy still fly, talk and need rescuing as usual. Controller N is Player N. "
                           "The game restarts to apply it (see below)."
            })) {
            Notification::CoopPlayerCountChanged(true);
        }
        UIWidgets::Spacer(0);
        {
            int players = std::clamp(CVarGetInteger("gCoopPlayers", 2), 2, 4);
            int index = players - 2;
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::Combo("Players", &index, coopPlayerCounts, IM_ARRAYSIZE(coopPlayerCounts))) {
                CVarSetInteger("gCoopPlayers", index + 2);
                Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
                Notification::CoopPlayerCountChanged(true);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("How many people are flying. The game restarts to apply it (see below).");
            }
            UIWidgets::CVarCheckbox("Double-tap for player count", "gCoopDoubleTap",
                                    { .tooltip = "Double-tap (or double-click) the game screen to switch between 1, "
                                                 "2, 3 and 4 players. A note shows the new count.",
                                      .defaultValue = true });
            UIWidgets::CVarCheckbox("Restart when the player count changes", "gCoopAutoRestart",
                                    { .tooltip = "A new player count needs a fresh start, so the game closes and "
                                                 "opens again by itself 3 seconds after you last change it (in the "
                                                 "menu or by double-tapping). Settings and saves are kept. Off: the "
                                                 "new count starts with the next level instead.",
                                      .defaultValue = true });
        }
        UIWidgets::Spacer(0);
        // @vrcoop: with the headset in use, the layouts are for the players on the monitor (one fewer)
        const int monitorPlayers = CVarGetInteger("gCoopPlayers", 2) - (VR::IsActive() ? 1 : 0);
        if (monitorPlayers <= 1) {
            ImGui::TextDisabled("Player 2 has the whole window (16:9)");
        } else if (monitorPlayers >= 3) {
            bool four = monitorPlayers >= 4;
            UIWidgets::CVarCombobox("Screen layout ", "gCoopLayoutMulti", std::span<const char*>(four ? coopLayouts4 : coopLayouts3, 3), {
                .tooltip = "One screen: everyone on this window.\n"
                           "Own windows: Player 1 stays here, every other player gets a window of their own (drag "
                           "them to other monitors). Double-click a window (or press F11 in it) for full screen; "
                           "closing one goes back to one screen.\n"
                           "Two windows: Players 1 and 2 here, the rest in a second window. DirectX only.",
                .defaultIndex = 0,
            });
        } else
            CoopLayoutCombo("Screen layout");
        UIWidgets::CVarCheckbox("Every view 16:9", "gCoopAll169", {
            .tooltip = "Gives every player a 16:9 view in the layouts that otherwise use 4:3 or stretched ones: two "
                       "players side by side or over and under, three players in one window (Player 1 on top, "
                       "Players 2 and 3 below), and the pairs in the two-window layouts. The views get smaller to "
                       "keep the shape, with black bars around them",
            .defaultValue = false,
        });
        UIWidgets::Spacer(0);
        UIWidgets::CVarCombobox("Enemy health", "gCoopEnemyHealth", coopEnemyHealth, {
                .tooltip = "Makes enemies and bosses tougher for a bigger team. Health bars look the same; they "
                           "just go down more slowly. Co-op only.",
                .defaultIndex = 0,
            });
        UIWidgets::CVarCheckbox("Independent Flight Controls (Experimental)", "gCoopIndependentFlight", {
                .tooltip = "On-rails levels: the Arwing, the Landmaster and the Blue Marine. Off: everyone flies at "
                           "one shared pace, and anyone's boost or brake sets it (in the Landmaster and Blue Marine, "
                           "Player 1's). On: boosting moves only you ahead and braking lets only you fall "
                           "behind, within limits; you ease back into formation afterwards. The level, enemies and "
                           "scripted events still follow the team. Somersaults only ever move the player doing them. "
                           "Takes effect right away, no restart needed.",
                .defaultValue = false
            });
        UIWidgets::Spacer(0);
        UIWidgets::CVarCheckbox("God mode", "gCoopGodMode", {
                .tooltip = "No player takes damage: shields never drop, so nobody goes down. Takes effect right "
                           "away. (Same as Cheats > Invincible.)",
                .defaultValue = false
            });
#ifdef _WIN32 // (nothing else has the check, see CoopUpdate.cpp)
        UIWidgets::Spacer(0);
        UIWidgets::CVarCheckbox("Check for updates when the game starts", "gCoopCheckUpdates", {
                .tooltip = "Asks GitHub whether a newer version is out, and offers to open the download page.",
                .defaultValue = true
            });
        if (ImGui::Button("Check for updates now")) {
            CoopUpdate_StartCheck(true);
        }
#endif
        UIWidgets::Spacer(0);
        ImGui::Text("Save state");
        if (ImGui::Button("Save state (F5)")) {
            SaveState_Request(1);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!SaveState_Have());
        if (ImGui::Button("Load state (F7)")) {
            SaveState_Request(2);
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("Saves the exact moment. Kept until you quit the game");
        ImGui::EndMenu();
    }
}
#endif

void DrawCheatsMenu() {
    if (UIWidgets::BeginMenu("Cheats")) {
        UIWidgets::CVarCheckbox("Infinite Lives", "gInfiniteLives");
        UIWidgets::CVarCheckbox("Invincible", "gInvincible");
        UIWidgets::CVarCheckbox("Unbreakable Wings", "gUnbreakableWings");
        UIWidgets::CVarCheckbox("Infinite Bombs", "gInfiniteBombs");
        UIWidgets::CVarCheckbox("Infinite Boost/Brake", "gInfiniteBoost");
        UIWidgets::CVarCheckbox("Hyper Laser", "gHyperLaser");
        UIWidgets::CVarSliderInt("Laser Range Multiplier: %d%%", "gLaserRangeMult", 15, 800, 100,
            { .tooltip = "Changes how far your lasers fly." });
        UIWidgets::CVarCheckbox("Rapid-fire mode", "gRapidFire", {
                .tooltip = "Hold A to keep firing. Release A to start charging a shot."
            });
#ifndef VR_STANDALONE // @quest: the headset's controllers don't press L (so are some entries of the Developer menu)
            if (CVarGetInteger("gRapidFire", 0) == 1) {
                ImGui::Dummy(ImVec2(22.0f, 0.0f));
                ImGui::SameLine();
                UIWidgets::CVarCheckbox("Hold L to Charge", "gLtoCharge", {
                    .tooltip = "If you prefer to not have auto-charge."
                });
            }
#endif
#ifndef VR_STANDALONE // @quest: needs a D-pad
        UIWidgets::CVarCheckbox("Self destruct button", "gHit64SelfDestruct", {
                .tooltip = "Press Down on the D-PAD to instantly self destruct."
            });
#endif
#ifndef ON_DEVICE
        UIWidgets::CVarCheckbox("Split-screen co-op", "gCoopSplitscreen", {
                .tooltip = "Up to 4 players fly the campaign together (see the Co-op menu). "
                           "Takes effect when the next level starts."
            });
#endif
        UIWidgets::CVarCheckbox("Start with Falco dead", "gHit64FalcoDead", {
                .tooltip = "Start the level with with Falco dead."
            });
        UIWidgets::CVarCheckbox("Start with Slippy dead", "gHit64SlippyDead", {
                .tooltip = "Start the level with with Slippy dead."
            });
        UIWidgets::CVarCheckbox("Start with Peppy dead", "gHit64PeppyDead", {
                .tooltip = "Start the level with with Peppy dead."
            });
        
        UIWidgets::CVarCheckbox("Score Editor", "gScoreEditor", { .tooltip = "Enable the score editor" });

        if (CVarGetInteger("gScoreEditor", 0) == 1) {
            UIWidgets::CVarSliderInt("Score: %d", "gScoreEditValue", 0, 999, 0,
                { .tooltip = "Increase or decrease the current mission score number" });
        }

        ImGui::EndMenu();
    }
}

static const char* debugInfoPages[6] = {
    "Object",
    "Check Surface",
    "Map",
    "Stage",
    "Effect",
    "Enemy",
};

static const char* logLevels[] = {
    "trace", "debug", "info", "warn", "error", "critical", "off",
};

void DrawDebugMenu() {
    if (UIWidgets::BeginMenu("Developer")) {
        if (UIWidgets::CVarCombobox("Log Level", "gDeveloperTools.LogLevel", logLevels, {
            .tooltip = "The log level determines which messages are printed to the "
                        "console. This does not affect the log file output",
            .defaultIndex = 1,
        })) {
            Ship::Context::GetInstance()->GetLogger()->set_level((spdlog::level::level_enum)CVarGetInteger("gDeveloperTools.LogLevel", 1));
        }

#ifdef __SWITCH__
        if (UIWidgets::CVarCombobox("Switch CPU Profile", "gSwitchPerfMode", SWITCH_CPU_PROFILES, {
            .tooltip = "Switches the CPU profile to a different one",
            .defaultIndex = (int)Ship::SwitchProfiles::STOCK
        })) {
            SPDLOG_INFO("Profile:: %s", SWITCH_CPU_PROFILES[CVarGetInteger("gSwitchPerfMode", (int)Ship::SwitchProfiles::STOCK)]);
            Ship::Switch::ApplyOverclock();
        }
#endif

#ifndef VR_STANDALONE // @quest: it stops the picture, which nobody could bear in a headset
        UIWidgets::WindowButton("Gfx Debugger", "gGfxDebuggerEnabled", GameUI::mGfxDebuggerWindow, {
            .tooltip = "Enables the Gfx Debugger window, allowing you to input commands, type help for some examples"
        });
#endif

        // UIWidgets::CVarCheckbox("Debug mode", "gEnableDebugMode", {
        //     .tooltip = "TBD"
        // });

        UIWidgets::CVarCheckbox("Level Selector", "gLevelSelector", {
            .tooltip = "Allows you to select any level from the main menu"
        });

        UIWidgets::CVarCheckbox("Skip Briefing", "gSkipBriefing", {
            .tooltip = "Allows you to skip the briefing sequence in level select"
        });

        UIWidgets::CVarCheckbox("Enable Expert Mode", "gForceExpertMode", {
            .tooltip = "Allows you to force expert mode"
        });

#ifndef VR_STANDALONE // @quest: needs L
        UIWidgets::CVarCheckbox("SFX Jukebox", "gSfxJukebox", {
            .tooltip = "Press L in the Expert Sound options to play sound effects from the game"
        });
#endif

        UIWidgets::CVarCheckbox("Disable Starfield interpolation", "gDisableStarsInterpolation", {
            .tooltip = "Disable starfield interpolation to increase performance on slower CPUs"
        });
        UIWidgets::CVarCheckbox("Disable Gamma Boost (Needs reload)", "gGraphics.GammaMode", {
            .tooltip = "Disables the game's Built-in Gamma Boost. Useful for modders",
            .defaultValue = false
        });

#ifndef VR_STANDALONE // @quest: needs L and a D-pad
        UIWidgets::CVarCheckbox("Spawner Mod", "gSpawnerMod", {
            .tooltip = "Spawn Scenery, Actors, Bosses, Sprites, Items, Effects and even Event Actors.\n"
                       "\n"
                       "Controls:\n"
                       "D-Pad left and right to set the object Id.\n"
                       "C-Right to change between spawn modes.\n"
                       "Analog stick sets the spawn position.\n"
                       "L-Trigger to spawn the object.\n"
                       "D-Pad UP to kill all objects.\n"
                       "D-Pad DOWN to freeze/unfreeze the ship speed.\n"
                       "WARNING: Spawning an object that's not loaded in memory will likely result in a crash."
        });
#endif

        UIWidgets::CVarCheckbox("Jump To Map", "gDebugJumpToMap", {
#ifdef VR_STANDALONE
            .tooltip = "Hold both triggers and press the right stick to get back to the map"
#else
            .tooltip = "Press Z + R + C-UP to get back to the map"
#endif
        });

#ifndef VR_STANDALONE // @quest: need L
        UIWidgets::CVarCheckbox("L To Warp Zone", "gDebugWarpZone", {
            .tooltip = "Press L to get into the Warp Zone"
        });

        UIWidgets::CVarCheckbox("L to Level Complete", "gDebugLevelComplete", {
            .tooltip = "Press L to Level Complete"
        });

        UIWidgets::CVarCheckbox("L to All-Range mode", "gDebugJumpToAllRange", {
            .tooltip = "Press L to switch to All-Range mode"
        });
#endif

        UIWidgets::CVarCheckbox("Disable Collision", "gDebugNoCollision", {
            .tooltip = "Disable vehicle collision"
        });
        
#ifndef VR_STANDALONE // @quest: needs a D-pad
        UIWidgets::CVarCheckbox("Speed Control", "gDebugSpeedControl", {
            .tooltip = "Arwing speed control. Use D-PAD Left and Right to Increase/Decrease the Arwing Speed, D-PAD Down to stop movement."
        });
#endif

        UIWidgets::CVarCheckbox("Debug Ending", "gDebugEnding", {
            .tooltip = "Jump to credits at the main menu"
        });

#ifndef VR_STANDALONE // @quest: needs L
        UIWidgets::CVarCheckbox("Debug Pause", "gLToDebugPause", {
            .tooltip = "Press L to toggle Debug Pause"
        });
        if (CVarGetInteger("gLToDebugPause", 0)) {
            ImGui::Dummy(ImVec2(22.0f, 0.0f));
            ImGui::SameLine();
            UIWidgets::CVarCheckbox("Frame Advance", "gLToFrameAdvance", {
            .tooltip = "Pressing L again advances one frame instead"
        });
        }
#endif

        if (CVarGetInteger(StringHelper::Sprintf("gCheckpoint.%d.Set", gCurrentLevel).c_str(), 0)) {
            if (UIWidgets::Button("Clear Checkpoint")) {
                CVarClear(StringHelper::Sprintf("gCheckpoint.%d.Set", gCurrentLevel).c_str());
                Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
            }
        } else if (gPlayer != NULL && gGameState == GSTATE_PLAY) {
            if (UIWidgets::Button("Set Checkpoint")) {
                CVarSetInteger(StringHelper::Sprintf("gCheckpoint.%d.Set", gCurrentLevel).c_str(), 1);
                CVarSetInteger(StringHelper::Sprintf("gCheckpoint.%d.gSavedPathProgress", gCurrentLevel).c_str(), gGroundSurface);
                CVarSetFloat(StringHelper::Sprintf("gCheckpoint.%d.gSavedPathProgress", gCurrentLevel).c_str(), (-gPlayer->pos.z) - 250.0f);
                CVarSetInteger(StringHelper::Sprintf("gCheckpoint.%d.gSavedObjectLoadIndex", gCurrentLevel).c_str(), gObjectLoadIndex);
                Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
            }
        }

        UIWidgets::Spacer(0);

        UIWidgets::WindowButton("Stats", "gStatsEnabled", GameUI::mStatsWindow, {
            .tooltip = "Shows the stats window, with your FPS and frametimes, and the OS you're playing on"
        });
#ifndef ON_DEVICE // @quest: needs a keyboard
        UIWidgets::WindowButton("Console", "gConsoleEnabled", GameUI::mConsoleWindow, {
            .tooltip = "Enables the console window, allowing you to input commands, type help for some examples"
        });
#endif

        ImGui::EndMenu();
    }
}

void GameMenuBar::DrawElement() {
#ifdef HANDHELD
    // @mobile: the game behind the menu steps back a little, and the menu keeps clear of a camera in the screen
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), screen, IM_COL32(0, 0, 0, 110));
    // (and the window where buttons are assigned fits the screen, whatever its size)
    const float top = ImGui::GetFrameHeight() + 4.0f;
    const float room = screen.x - Handheld::InsetLeft() - Handheld::InsetRight();
    ImGui::SetWindowPos("Input Editor", ImVec2(Handheld::InsetLeft() + std::max(0.0f, (room - 760.0f) * 0.5f), top));
    ImGui::SetWindowSize("Input Editor", ImVec2(std::min(room, 760.0f), screen.y - top - 4.0f));
#endif
    if(ImGui::BeginMenuBar()){
#ifdef HANDHELD
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + Handheld::InsetLeft());
#endif
        DrawMenuBarIcon();

        DrawGameMenu();

        ImGui::SetCursorPosY(0.0f);

        DrawSettingsMenu();

        ImGui::SetCursorPosY(0.0f);

        DrawEnhancementsMenu();

        ImGui::SetCursorPosY(0.0f);

#ifdef ENABLE_VR
        DrawVRMenu();

        ImGui::SetCursorPosY(0.0f);
#endif

#ifdef VR_STANDALONE
        DrawARMenu();

        ImGui::SetCursorPosY(0.0f);

        DrawNetMenu();

        ImGui::SetCursorPosY(0.0f);
#endif

#ifdef HANDHELD
        ArTable::DrawMenu();

        ImGui::SetCursorPosY(0.0f);

        DrawNetMenu();

        ImGui::SetCursorPosY(0.0f);
#endif

        DrawCheatsMenu();

        ImGui::SetCursorPosY(0.0f);

        DrawPostFxMenu();

        ImGui::SetCursorPosY(0.0f);

#ifndef ON_DEVICE
        DrawStereoMenu();

        ImGui::SetCursorPosY(0.0f);

        DrawCoopMenu();
#endif

        ImGui::SetCursorPosY(0.0f);

        ImGui::SetCursorPosY(0.0f);

        DrawDebugMenu();

#ifdef HANDHELD
        // (a way out for a finger, where one looks for it)
        const float width = ImGui::GetFrameHeight() * 1.8f;
        Handheld::TopRowNeeds(ImGui::GetCursorPosX() - Handheld::InsetLeft() + width);
        ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - Handheld::InsetRight() - width, 0.0f));
        if (ImGui::Button(ICON_FA_TIMES, ImVec2(width, 0.0f))) {
            VR::CloseMenu();
        }
#endif

        ImGui::EndMenuBar();
    }
    DrawQuestion();
    VR::MenuHovers(ImGui::IsAnyItemHovered());
}
