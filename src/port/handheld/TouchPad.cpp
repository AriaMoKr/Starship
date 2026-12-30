#ifdef HANDHELD
#include "TouchPad.h"
#include "Handheld.h"
#include "ArTable.h"

#include <SDL2/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <utility>
#include <vector>

#include "port/ui/UIWidgets.h"
#include "window/gui/IconsFontAwesome4.h"

extern "C" float gLusUiScale; // (libultraship's Gui.cpp)

namespace TouchPad {
namespace {

using Clock = std::chrono::steady_clock;

// All places and sizes in units of 1/145 inch (0.175 mm), as in the menu, so that they're the same on every screen
enum class From { Left, Right, Top }; // Left and Right: from the lower corners. Top: from the middle of the upper edge

struct Button {
    uint32_t scenes; // when it's there
    const char* name;
    uint16_t bits; // the N64's button
    From from;
    float x, y, size; // (its radius)
};

constexpr uint32_t In(int scene) {
    return 1u << scene;
}
constexpr uint32_t kFlying = In(TOUCH_FLIGHT) | In(TOUCH_FLIGHT_ON) | In(TOUCH_ARRIVAL);
constexpr uint32_t kMap = In(TOUCH_MAP) | In(TOUCH_MAP_COURSE) | In(TOUCH_MAP_SELECTOR);
constexpr uint32_t kMenus = In(TOUCH_MENU) | In(TOUCH_SOUND) | In(TOUCH_MUSIC);
constexpr uint32_t kWithStick = kFlying | kMap | kMenus | In(TOUCH_COURSES) | In(TOUCH_PAUSE);

constexpr Button kButtons[] = {
    // The laser is where the right thumb rests. The three around it have the same distance from it
    { kFlying, "Fire", BTN_A, From::Right, 92.0f, 92.0f, 50.0f },
    { kFlying, "Bomb", BTN_B, From::Right, 207.0f, 80.0f, 36.0f },
    { kFlying, "Brake", BTN_CDOWN, From::Right, 175.0f, 171.0f, 38.0f },
    { kFlying, "Boost", BTN_CLEFT, From::Right, 88.0f, 207.0f, 38.0f },
    { kFlying, "Roll", BTN_R, From::Right, 88.0f, 296.0f, 34.0f },
    { kFlying, "Roll", BTN_Z, From::Left, 88.0f, 296.0f, 34.0f },
    { kFlying, ICON_FA_COMMENT, BTN_CRIGHT, From::Top, -62.0f, 26.0f, 21.0f },
    { In(TOUCH_FLIGHT), ICON_FA_PAUSE, BTN_START, From::Top, 62.0f, 26.0f, 21.0f },
    { In(TOUCH_ARRIVAL), "Skip", BTN_START, From::Top, 62.0f, 26.0f, 21.0f },
    { kFlying, ICON_FA_CAMERA, BTN_CUP, From::Top, 112.0f, 26.0f, 21.0f },
    { In(TOUCH_PAUSE), ICON_FA_PLAY, BTN_START, From::Top, 62.0f, 26.0f, 21.0f },
    { In(TOUCH_PAUSE), ICON_FA_CROSSHAIRS, BTN_R, From::Top, 112.0f, 26.0f, 21.0f }, // (shows the sight, or not)
    // Outside of the flight the main thing is in the laser's place
    { In(TOUCH_SKIP) | In(TOUCH_BRIEFING), "Skip", BTN_START, From::Right, 92.0f, 92.0f, 50.0f },
    { In(TOUCH_START), "Start", BTN_START, From::Right, 92.0f, 92.0f, 50.0f },
    { In(TOUCH_MUSIC), "Play", BTN_A, From::Right, 92.0f, 92.0f, 50.0f },
    { In(TOUCH_PAUSE) | In(TOUCH_GO_ON) | In(TOUCH_MENU) | In(TOUCH_SOUND) | kMap | In(TOUCH_COURSES), "OK", BTN_A, From::Right, 92.0f, 92.0f,
      50.0f },
    { In(TOUCH_BRIEFING), "Next", BTN_A, From::Right, 207.0f, 80.0f, 36.0f },
    { kMenus, "Back", BTN_B, From::Right, 207.0f, 80.0f, 36.0f },
    // (the map's others are higher: the planets of this game are below)
    { In(TOUCH_COURSES), "Back", BTN_B, From::Right, 175.0f, 171.0f, 38.0f },
    { In(TOUCH_MAP_COURSE), "Course", BTN_START, From::Right, 175.0f, 171.0f, 38.0f },
    { In(TOUCH_MAP_SELECTOR), "Part 2", BTN_R, From::Right, 175.0f, 171.0f, 38.0f },
    { In(TOUCH_SOUND), "Test", BTN_R, From::Right, 175.0f, 171.0f, 38.0f },
    { In(TOUCH_MUSIC), "View", BTN_CRIGHT, From::Right, 175.0f, 171.0f, 38.0f },
    { In(TOUCH_MAP) | In(TOUCH_MAP_COURSE), ICON_FA_SEARCH_PLUS, BTN_R, From::Right, 88.0f, 296.0f, 34.0f },
    { In(TOUCH_MAP) | In(TOUCH_MAP_COURSE), ICON_FA_SEARCH_MINUS, BTN_Z, From::Left, 88.0f, 296.0f, 34.0f },
};
constexpr int kCount = (int)std::size(kButtons);
constexpr int kStick = kCount;      // what a finger is on, if it isn't a button
constexpr float kStickSize = 58.0f; // so far from the middle is all the way

struct Touch {
    SDL_FingerID finger;
    int on;                 // a button's number, or kStick
    float startX, startY;   // the stick's middle
    float x, y;             // now
};

// Which button to roll with, and what's still to be done for it: the game rolls when it's pressed twice within ten steps, so a short tap
// is followed by a second press
struct Roll {
    uint16_t bits;
    bool held = false;
    Clock::time_point since;
    int steps = 0; // left: the last two of them press it
};

std::mutex sLock; // (fingers come in Android's thread, all else is in the game's)
std::vector<Touch> sTouches;
uint32_t sTapped = 0; // buttons that were pressed since the last step, even if they're up again
Roll sRolls[] = { { BTN_Z }, { BTN_R } };
int sScene = TOUCH_NOTHING;      // which buttons there are
Clock::time_point sSceneSince{}; // (so long)
// What the menu says and what the screen is like. The game's thread looks it up for each picture
int sMode = 0;                       // 0 the buttons come and go by themselves, 1 always there, 2 never
float sWidth = 0.0f, sHeight = 0.0f; // the screen's, in units
float sUnit = 1.0f;                  // the screen's pixels in one of them
float sInset = 0.0f;                 // what a camera takes at the sides
float sLift = 0.0f;                  // so much higher than on a phone are the buttons
enum class Used { Nothing, Screen, Pad } sUsed = Used::Nothing; // what the player has used last. (A keyboard counts as a gamepad)
bool sPadThere = false;                                         // whether there is one at all

void LookUp(ImVec2 screen, bool padThere) {
    // (from MobileActivity.java. The menu's scale also goes by how large the owner wants letters to be)
    static const float sFine = [] {
        const char* scale = getenv("STARSHIP_TOUCH_SCALE");
        return (scale != nullptr) ? std::clamp((float)atof(scale), 1.0f, 6.0f) : gLusUiScale;
    }();
    sPadThere = padThere;
    sMode = CVarGetInteger("gMobile.Touch", 0);
    // (in a narrow window, as on a tablet that's held upright, they get smaller: both thumbs' buttons have to fit side by side)
    sUnit = std::min(sFine * std::clamp(CVarGetFloat("gMobile.TouchSize", 1.0f), 0.6f, 1.6f), screen.x / 580.0f);
    sWidth = screen.x / sUnit;
    sHeight = screen.y / sUnit;
    sInset = Handheld::ScreenInset() / sUnit;
    // On a tablet the thumbs rest higher
    sLift = std::clamp((sHeight - 372.0f) * 0.35f, 0.0f, 130.0f) + CVarGetFloat("gMobile.TouchHeight", 0.0f) * sHeight;
}

bool There(int button) {
    return (kButtons[button].scenes >> sScene) & 1;
}

// The buttons of another scene. When something interrupts the flight for a moment, the thumbs can stay where they are: what they hold
// counts again as soon as it's back
void ChangeScene(int scene) {
    if (scene == sScene) {
        return;
    }
    sScene = scene;
    sSceneSince = Clock::now();
    std::erase_if(sTouches, [](const Touch& t) {
        return (t.on != kStick) && !There(t.on) && (!(kButtons[t.on].scenes & kFlying) || (kButtons[t.on].from == From::Top));
    });
    for (int i = 0; i < kCount; i++) {
        sTapped &= There(i) ? ~0u : ~(1u << i);
    }
}

ImVec2 Place(const Button& button) {
    switch (button.from) {
        case From::Left:
            return { sInset + button.x, sHeight - button.y - sLift };
        case From::Right:
            return { sWidth - sInset - button.x, sHeight - button.y - sLift };
        default:
            return { sWidth * 0.5f + button.x, button.y };
    }
}

// The button there, or -1. A finger doesn't have to hit it exactly
int ButtonAt(float x, float y) {
    int nearest = -1;
    float least = 1.25f;
    for (int i = 0; i < kCount; i++) {
        if (!There(i)) {
            continue;
        }
        const ImVec2 at = Place(kButtons[i]);
        const float away = hypotf(x - at.x, y - at.y) / kButtons[i].size;
        if (away < least) {
            least = away;
            nearest = i;
        }
    }
    return nearest;
}

bool Wanted() {
    return (sMode == 1) || ((sMode == 0) && ((sUsed == Used::Screen) || ((sUsed == Used::Nothing) && !sPadThere)));
}

// The stick's way from its middle, each from -1 to 1
ImVec2 StickOf(const Touch& touch) {
    const float dx = (touch.x - touch.startX) / kStickSize, dy = (touch.y - touch.startY) / kStickSize;
    const float far = hypotf(dx, dy);
    return (far > 1.0f) ? ImVec2(dx / far, dy / far) : ImVec2(dx, dy);
}

} // namespace

void Watch(const SDL_Event* event) {
    switch (event->type) {
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_KEYDOWN: {
            std::lock_guard lock(sLock);
            sUsed = Used::Pad;
            return;
        }
        case SDL_CONTROLLERAXISMOTION:
            if (abs(event->caxis.value) > 16000) {
                std::lock_guard lock(sLock);
                sUsed = Used::Pad;
            }
            return;
        case SDL_FINGERDOWN:
        case SDL_FINGERMOTION:
        case SDL_FINGERUP:
            break;
        default:
            return;
    }
    std::lock_guard lock(sLock);
    const float x = event->tfinger.x * sWidth, y = event->tfinger.y * sHeight;
    const auto it = std::find_if(sTouches.begin(), sTouches.end(), [&](const Touch& t) { return t.finger == event->tfinger.fingerId; });
    if (event->type == SDL_FINGERDOWN) {
        if (it != sTouches.end()) {
            sTouches.erase(it);
        }
        const bool wereThere = Wanted();
        sUsed = Used::Screen;
        if (!wereThere || Handheld::MenuOpen() || ArTable::Places()) {
            return; // (this one only brings them back)
        }
        int on = ButtonAt(x, y);
        if ((on >= 0) && !(kFlying & In(sScene)) && (Clock::now() - sSceneSince < std::chrono::milliseconds(400))) {
            return; // (it was meant for what was in this place a moment ago)
        }
        if ((on < 0) && (kWithStick & In(sScene)) && (x < sWidth * 0.45f) &&
            std::none_of(sTouches.begin(), sTouches.end(), [](const Touch& t) { return t.on == kStick; })) {
            on = kStick;
        }
        if (on >= 0) {
            sTouches.push_back({ event->tfinger.fingerId, on, x, y, x, y });
            sTapped |= (on < kCount) ? (1u << on) : 0;
        }
        return;
    }
    if (it == sTouches.end()) {
        return;
    }
    if (event->type == SDL_FINGERUP) {
        sTouches.erase(it);
        return;
    }
    it->x = x;
    it->y = y;
    if (it->on == kStick) {
        // The stick follows a thumb that goes too far, so that the way back begins at once
        const float dx = x - it->startX, dy = y - it->startY, far = hypotf(dx, dy);
        if (far > kStickSize) {
            it->startX += dx * (1.0f - kStickSize / far);
            it->startY += dy * (1.0f - kStickSize / far);
        }
    } else if ((kFlying & In(sScene)) && There(it->on) && (kButtons[it->on].from == From::Right)) {
        // In flight the thumb can slide from one button to the next
        const int on = ButtonAt(x, y);
        if ((on >= 0) && (on != it->on) && (kButtons[on].from == From::Right)) {
            it->on = on;
            sTapped |= 1u << on;
        }
    }
}

void Window::Draw() {
    ImGuiViewport* screen = ImGui::GetMainViewport();
    bool there;
    std::vector<Touch> touches;
    bool padThere = false;
    for (int i = 0; (i < SDL_NumJoysticks()) && !padThere; i++) {
        padThere = SDL_IsGameController(i);
    }
    {
        std::lock_guard lock(sLock);
        LookUp(screen->Size, padThere);
        ChangeScene(ArTable::Lost() ? (int)TOUCH_NOTHING : (int)TouchPad_Scene()); // (the thumbs can stay where they are)
        there = Wanted() && !Handheld::MenuOpen() && !ArTable::Places();
        if (!there) {
            sTouches.clear();
        }
        touches = sTouches;
    }
    static bool sWasThere = false;
    if (std::exchange(sWasThere, there) != there) {
        Handheld::FingersFly(there);
    }
    if (!there) {
        return;
    }
    const float shown = std::clamp(CVarGetFloat("gMobile.TouchShown", 0.5f), 0.1f, 1.0f);
    ImDrawList* list = ImGui::GetForegroundDrawList(screen);
    const auto put = [&](ImVec2 at) { return ImVec2(screen->Pos.x + at.x * sUnit, screen->Pos.y + at.y * sUnit); };
    const auto colour = [&](int grey, float alpha) { return IM_COL32(grey, grey, grey, (int)(255 * std::min(1.0f, alpha * shown * 2.0f))); };

    for (int i = 0; i < kCount; i++) {
        if (!There(i)) {
            continue;
        }
        const Button& button = kButtons[i];
        const bool pressed = std::any_of(touches.begin(), touches.end(), [i](const Touch& t) { return t.on == i; });
        const ImVec2 at = put(Place(button));
        const float size = button.size * sUnit;
        list->AddCircleFilled(at, size, pressed ? colour(255, 0.4f) : colour(0, 0.22f), 48);
        list->AddCircle(at, size, colour(255, 0.45f), 48, 1.6f * sUnit);
        const bool sign = (uint8_t)button.name[0] >= 0x80; // (a picture from Font Awesome)
        const float letters = ((button.from == From::Top) ? (sign ? 19.0f : 13.0f) : sign ? 24.0f : (button.size > 45.0f) ? 20.0f : 15.0f) * sUnit;
        const ImVec2 words = ImGui::GetFont()->CalcTextSizeA(letters, FLT_MAX, 0.0f, button.name);
        list->AddText(ImGui::GetFont(), letters, ImVec2(at.x - words.x * 0.5f, at.y - words.y * 0.5f), colour(255, 0.75f), button.name);
        if (button.name[0] == 'R') {
            // (an arrow says which way)
            const float way = (button.bits == BTN_Z) ? -1.0f : 1.0f, x = at.x + way * size * 0.72f, side = 4.5f * sUnit;
            list->AddTriangleFilled(ImVec2(x + way * side, at.y), ImVec2(x - way * side * 0.6f, at.y - side), ImVec2(x - way * side * 0.6f, at.y + side),
                                    colour(255, 0.75f));
        }
    }

    if (!(kWithStick & In(sScene))) {
        return;
    }
    // The stick: where the thumb is, or faintly where it could come down
    const auto stick = std::find_if(touches.begin(), touches.end(), [](const Touch& t) { return t.on == kStick; });
    const bool held = stick != touches.end();
    const ImVec2 middle = held ? ImVec2(stick->startX, stick->startY) : ImVec2(sInset + 120.0f, sHeight - 120.0f - sLift);
    const ImVec2 way = held ? StickOf(*stick) : ImVec2(0.0f, 0.0f);
    list->AddCircleFilled(put(middle), kStickSize * sUnit, colour(0, 0.18f), 48);
    list->AddCircle(put(middle), kStickSize * sUnit, colour(255, held ? 0.45f : 0.3f), 48, 1.6f * sUnit);
    list->AddCircleFilled(put(ImVec2(middle.x + way.x * kStickSize, middle.y + way.y * kStickSize)), 26.0f * sUnit, colour(255, held ? 0.4f : 0.2f), 32);
}

void DrawMenu() {
    static const char* modes[] = { "When no gamepad is used", "Always", "Never" };
    if (UIWidgets::BeginMenu("Buttons on the screen")) {
        ImGui::Dummy(ImVec2(300.0f, 0.0f));
        UIWidgets::CVarCombobox("Show them", "gMobile.Touch", modes, { .defaultIndex = 0 });
        UIWidgets::CVarSliderFloat("Size", "gMobile.TouchSize", 0.7f, 1.5f, 1.0f, { .format = "%.2f", .step = 0.05f });
        UIWidgets::CVarSliderFloat("How well they can be seen", "gMobile.TouchShown", 0.1f, 1.0f, 0.5f, { .format = "%.2f", .step = 0.05f });
        UIWidgets::CVarSliderFloat("Higher up or lower down", "gMobile.TouchHeight", -0.1f, 0.3f, 0.0f, { .format = "%.2f", .step = 0.02f });
        ImGui::EndMenu();
    }
}

} // namespace TouchPad

extern "C" void TouchPad_Read(OSContPad* pad) {
    using namespace TouchPad;
    std::lock_guard lock(sLock);
    if (Handheld::MenuOpen() || ArTable::Places() || !Wanted()) {
        sTouches.clear();
        sTapped = 0;
        for (Roll& roll : sRolls) {
            roll.held = false;
            roll.steps = 0;
        }
        return;
    }
    uint16_t bits = 0;
    for (int i = 0; i < kCount; i++) {
        if (There(i) && (((sTapped >> i) & 1) || std::any_of(sTouches.begin(), sTouches.end(), [i](const Touch& t) { return t.on == i; }))) {
            bits |= kButtons[i].bits;
        }
    }
    sTapped = 0;

    const auto now = Clock::now();
    for (Roll& roll : sRolls) {
        const bool held = (bits & roll.bits) && (kFlying & In(sScene));
        if (held && !roll.held) {
            roll.since = now;
            roll.steps = 0;
        } else if (!held && roll.held && (now - roll.since < std::chrono::milliseconds(200))) {
            roll.steps = 3;
        }
        roll.held = held;
        if (!held && (roll.steps > 0) && (--roll.steps < 2)) {
            bits |= roll.bits;
        }
    }
    pad->button |= bits;

    for (const Touch& touch : sTouches) {
        if ((touch.on == kStick) && (kWithStick & In(sScene))) {
            const ImVec2 way = StickOf(touch);
            const float far = hypotf(way.x, way.y);
            if (far > 0.08f) {
                // (the game ignores a stick's first 16 steps, and has the most at 76)
                const float steps = 16.0f + 62.0f * (far - 0.08f) / 0.92f;
                pad->stick_x = (int8_t)std::clamp(lroundf(way.x / far * steps), -80L, 80L);
                pad->stick_y = (int8_t)std::clamp(lroundf(-way.y / far * steps), -80L, 80L);
            }
        }
    }
}

#endif
