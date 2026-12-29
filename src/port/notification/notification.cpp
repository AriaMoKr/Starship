
#include "notification.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>
#include <imgui_internal.h>
#include "macros.h"
#include <libultraship/libultraship.h>
#include "port/vr/VRManager.h"
#include "port/handheld/Handheld.h"
#include "port/net/CoopNet.h"

extern "C" bool gCoopRestartAfterExit;
#ifdef HANDHELD
extern "C" float gLusUiScale; // (libultraship's Gui.cpp)
#endif
extern "C" void SaveState_Request(int what);

namespace Notification {

static uint32_t nextId = 0;
static std::vector<Options> notifications = {};

// @vrcoop: in seconds. Not ImGui's time: the headset's menu has its own ImGui context, which draws the notes too, and
// its time starts when the menu is opened
static double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// @coop: a new player count needs a fresh start, so the game restarts by itself a few seconds after the count was
// last changed (time to double-tap through the counts first). Back at the count it started with: no restart.
// Co-op > "Restart when the player count changes"
static constexpr double kCoopRestartDelay = 3.0;
static double sCoopRestartAt = -1.0;
static int sCoopStartCount = -1;

static int CoopPlayerCount() {
    return CVarGetInteger("gCoopSplitscreen", 0) ? std::clamp(CVarGetInteger("gCoopPlayers", 2), 2, 4) : 1;
}

void CoopPlayerCountChanged(bool announce) {
    SPDLOG_INFO("[coop] player count set to {} ({}; the game started with {})", CoopPlayerCount(),
                announce ? "Co-op menu" : "double-tap", sCoopStartCount);
    if (!CVarGetInteger("gCoopAutoRestart", 1) || (sCoopStartCount < 0) || CoopNet_IsOn()) {
        return;
    }
    if (CoopPlayerCount() == sCoopStartCount) {
        sCoopRestartAt = -1.0;
        Emit({ .prefix = "Players:",
               .message = std::to_string(sCoopStartCount),
               .messageColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
               .suffix = "as before, no restart needed",
               .suffixColor = ImVec4(0.7f, 0.7f, 0.7f, 1.0f),
               .remainingTime = 3.0f });
        return;
    }
    sCoopRestartAt = Now() + kCoopRestartDelay;
    if (announce) {
        int n = CoopPlayerCount();
        Emit({ .prefix = "Players:",
               .message = (n == 1) ? std::string("1 (single player)") : (std::to_string(n) + " (split-screen co-op)"),
               .messageColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
               .suffix = "the game restarts in 3 seconds",
               .suffixColor = ImVec4(0.7f, 0.7f, 0.7f, 1.0f),
               .remainingTime = 5.0f });
    }
}

static void CoopRestartTick() {
    if (sCoopStartCount < 0) {
        sCoopStartCount = CoopPlayerCount();
    }
    if (CoopNet_IsOn()) {
        sCoopRestartAt = -1.0; // (asked for just before the start: it would end the game for everybody)
    }
    if ((sCoopRestartAt < 0.0) || (Now() < sCoopRestartAt)) {
        return;
    }
    sCoopRestartAt = -1.0;
    if (!CVarGetInteger("gCoopAutoRestart", 1) || (CoopPlayerCount() == sCoopStartCount)) {
        return;
    }
    SPDLOG_INFO("[coop] restarting the game for {} players (was {})", CoopPlayerCount(), sCoopStartCount);
    CVarSave();
    gCoopRestartAfterExit = true;
    Ship::Context::GetInstance()->GetWindow()->Close();
}

// @coop: double-tap (or double-click) the game screen to cycle 1, 2, 3, 4 players, with a note saying what it did.
// Not on a menu or window (those get the clicks). Co-op > "Double-tap for player count"
// @vrcoop: nor in VR. In the headset's menu the trigger is the mouse button, so two quick pulls beside the menu would do
// it, and the game would restart for everybody.
static void CoopDoubleTapPlayers() {
#ifdef HANDHELD
    return; // @mobile: (a finger on the screen isn't meant for this)
#endif
    if (VR::IsActive() || CoopNet_IsOn() || !CVarGetInteger("gCoopDoubleTap", 1) ||
        !ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        return;
    }
    // The game picture sits in a full-screen dock window, so "over the game" means that window or nothing
    ImGuiWindow* over = GImGui->HoveredWindow;
    if ((over != nullptr) && (strcmp(over->RootWindow->Name, "Main - Deck") != 0) &&
        (strcmp(over->RootWindow->Name, "Main Game") != 0)) {
        return;
    }
    int now = CVarGetInteger("gCoopSplitscreen", 0) ? std::clamp(CVarGetInteger("gCoopPlayers", 2), 2, 4) : 1;
    int next = (now % 4) + 1;
    if (next == 1) {
        CVarSetInteger("gCoopSplitscreen", 0);
    } else {
        CVarSetInteger("gCoopSplitscreen", 1);
        CVarSetInteger("gCoopPlayers", next);
    }
    Ship::Context::GetInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    bool restart = CVarGetInteger("gCoopAutoRestart", 1) && (next != sCoopStartCount);
    Emit({ .prefix = "Players:",
           .message = (next == 1) ? std::string("1 (single player)") : (std::to_string(next) + " (split-screen co-op)"),
           .messageColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
           .suffix = restart ? "the game restarts in 3 seconds" : "starts with the next level",
           .suffixColor = ImVec4(0.7f, 0.7f, 0.7f, 1.0f),
           .remainingTime = 5.0f });
    if (restart) {
        CoopPlayerCountChanged(false);
    } else if (next == sCoopStartCount) {
        sCoopRestartAt = -1.0;
    }
}

void Window::Draw() {
    CoopDoubleTapPlayers();
    // @coop: save states: F5 saves, F7 loads (not while typing in a text box)
    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
            SaveState_Request(1);
        } else if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) {
            SaveState_Request(2);
        }
    }
    CoopRestartTick();
    auto vp = ImGui::GetMainViewport();

#ifdef HANDHELD
    const float margin = 30.0f + Handheld::ScreenInset(); // @mobile: (beside a camera in the screen, and under the buttons at the top)
    const float top = 54.0f * gLusUiScale;
#else
    const float margin = 30.0f;
    const float top = margin;
#endif
    const float padding = 10.0f;

    int position = CVarGetInteger("gNotifications.Position", 0);

    // Top Left
    ImVec2 basePosition;
    switch (position) {
        case 0: // Top Left
            basePosition = ImVec2(vp->Pos.x + margin, vp->Pos.y + top);
            break;  
        case 1: // Top Right
            basePosition = ImVec2(vp->Pos.x + vp->Size.x - margin, vp->Pos.y + top);
            break;
        case 2: // Bottom Left
            basePosition = ImVec2(vp->Pos.x + margin, vp->Pos.y + vp->Size.y - margin);
            break;
        case 3: // Bottom Right
            basePosition = ImVec2(vp->Pos.x + vp->Size.x - margin, vp->Pos.y + vp->Size.y - margin);
            break;
        case 4: // Hidden
            return;
    }

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, CVarGetFloat("gNotifications.BgOpacity", 0.5f)));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.0f);

    for (int index = 0; index < notifications.size(); ++index) {
        auto& notification = notifications[index];
        int inverseIndex = -ABS(index - (notifications.size() - 1));

        ImGui::SetNextWindowViewport(vp->ID);
        if (notification.remainingTime < 4.0f) {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, (notification.remainingTime - 1) / 3.0f);
        } else {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
        }

        ImGui::Begin(("notification#" + std::to_string(notification.id)).c_str(), nullptr,
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoInputs |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar
        );

#ifdef HANDHELD
        const float size = 1.15f; // @mobile: (the letters there are large already)
#else
        const float size = 1.8f;
#endif
        ImGui::SetWindowFontScale(CVarGetFloat("gNotifications.Size", size)); // Make this adjustable

        ImVec2 notificationPos;
        switch (position) {
            case 0: // Top Left
                notificationPos = ImVec2(basePosition.x, basePosition.y + ((ImGui::GetWindowSize().y + padding) * inverseIndex));
                break;
            case 1: // Top Right
                notificationPos = ImVec2(basePosition.x - ImGui::GetWindowSize().x, basePosition.y + ((ImGui::GetWindowSize().y + padding) * inverseIndex));
                break;
            case 2: // Bottom Left
                notificationPos = ImVec2(basePosition.x, basePosition.y - ((ImGui::GetWindowSize().y + padding) * (inverseIndex + 1)));
                break;
            case 3: // Bottom Right
                notificationPos = ImVec2(basePosition.x - ImGui::GetWindowSize().x, basePosition.y - ((ImGui::GetWindowSize().y + padding) * (inverseIndex + 1)));
                break;
        }

        ImGui::SetWindowPos(notificationPos);

        if (notification.itemIcon != nullptr) {
            ImGui::Image(Ship::Context::GetInstance()->GetWindow()->GetGui()->GetTextureByName(notification.itemIcon), ImVec2(24, 24));
            ImGui::SameLine();
        }
        if (!notification.prefix.empty()) {
            ImGui::TextColored(notification.prefixColor, "%s", notification.prefix.c_str());
            ImGui::SameLine();
        }
        ImGui::TextColored(notification.messageColor, "%s", notification.message.c_str());
        if (!notification.suffix.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(notification.suffixColor, "%s", notification.suffix.c_str());
        }

        ImGui::End();
        ImGui::PopStyleVar();
    }

    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}


void Window::UpdateElement() {
    // (@lan: by the clock. In the headset nothing comes by here while the menu is closed, and a new note mustn't pay for that)
    const double now = Now();
#ifndef VR_STANDALONE
    // (what there is before the first picture begins with it: until then the game has been loading)
    static bool sIsFirst = true;
    if (std::exchange(sIsFirst, false)) {
        for (auto& notification : notifications) {
            notification.until = now + notification.remainingTime;
        }
    }
#endif

    for (int index = 0; index < notifications.size(); ++index) {
        auto& notification = notifications[index];

        notification.remainingTime = (float)(notification.until - now);

        // remove notification if it has expired
        if (notification.remainingTime <= 0) {
            notifications.erase(notifications.begin() + index);
            --index;
        }
    }
}

void Emit(Options notification) {
    notification.id = nextId++;
    if (notification.remainingTime == 0.0f) {
        notification.remainingTime = CVarGetFloat("gNotifications.Duration", 10.0f);
    }
    notification.until = Now() + notification.remainingTime;
    notifications.push_back(notification);
    // Audio_PlaySoundGeneral(NA_SE_SY_METRONOME, &D_801333D4, 4, &D_801333E0, &D_801333E0, &D_801333E8);
}

} // namespace Notification
