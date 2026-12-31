#ifdef HANDHELD
#include "Handheld.h"
#include "ArTable.h"
#include "TouchPad.h"

#include <SDL2/SDL.h>
#include <jni.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <libultraship/libultraship.h>
#include "controller/controldeck/ControlDeck.h"
#include "controller/physicaldevice/ConnectedPhysicalDeviceManager.h"
#include "window/gui/Gui.h"

extern "C" float gLusUiScale; // (libultraship's Gui.cpp)

namespace Handheld {
namespace {

using Clock = std::chrono::steady_clock;

// What Android's threads have told, for the game's thread. (Counted, not looked up once for each picture: a short press can fall
// between two of them)
std::atomic<int> sMenuPresses{ 0 };
std::atomic<int> sBackPresses{ 0 }, sClosePresses{ 0 }; // "back" and B on a gamepad
std::atomic<int> sSystemBacks{ 0 };                      // Android's own "back"
std::atomic<bool> sWasAway{ false };
std::atomic<int> sInsetLeft{ 0 }, sInsetRight{ 0 }; // in the screen's pixels

// (any number: it only has to be another one than the controller window's)
constexpr int32_t kBlock = 0x4D4F42;

std::atomic<bool> sOpen{ false };
bool sCloseAsked = false; // from inside the menu: it has to be drawn to its end first
bool sLettingGo = false; // the menu is closed, but something that was pressed in it is still down
Clock::time_point sLast;

// ---- Where the pointer is: under a finger, or wherever a gamepad's stick has moved it to -----------------------------

struct Pointer {
    float x = 0.0f, y = 0.0f; // in the menu's pixels
    bool there = false;
    bool down = false;
    bool byStick = false;
    float wheel = 0.0f;
} sPointer;

struct FingerEvent {
    Uint32 type;
    float x, y; // in shares of the screen
};

std::mutex sFingerLock;
std::deque<FingerEvent> sFingerEvents; // the first finger's
SDL_FingerID sFinger = 0;
bool sFingerDown = false;

// Handhelds with a gamepad of their own often have plain buttons for L2 and R2. On Android SDL only takes triggers that can be
// pressed halfway, so those two did nothing (they brake and boost)
void FindTriggers(int device) {
    char* known = SDL_GameControllerMappingForDeviceIndex(device);
    std::string mapping = (known != nullptr) ? known : "";
    SDL_free(known);
    if (mapping.empty() || (mapping.find("trigger:") != std::string::npos)) {
        return;
    }
    if (mapping.back() != ',') {
        mapping += ',';
    }
    mapping += "lefttrigger:b15,righttrigger:b16,"; // (SDL's numbers for Android's L2 and R2)
    if (SDL_GameControllerAddMapping(mapping.c_str()) >= 0) {
        const char* name = SDL_GameControllerNameForIndex(device);
        SPDLOG_INFO("Gamepad \"{}\": its L2 and R2 are buttons", (name != nullptr) ? name : "?");
    }
}

// (Android's threads call this)
int SDLCALL WatchEvents(void*, SDL_Event* event) {
    TouchPad::Watch(event);
    ArTable::Watch(event);
    if (event->type == SDL_CONTROLLERDEVICEADDED) {
        FindTriggers(event->cdevice.which);
        return 0;
    }
    if (event->type == SDL_CONTROLLERBUTTONDOWN) {
        sBackPresses += (event->cbutton.button == SDL_CONTROLLER_BUTTON_BACK);
        sClosePresses += (event->cbutton.button == SDL_CONTROLLER_BUTTON_B);
        return 0;
    }
    if ((event->type != SDL_FINGERDOWN) && (event->type != SDL_FINGERMOTION) && (event->type != SDL_FINGERUP)) {
        return 0;
    }
    std::lock_guard lock(sFingerLock);
    if (event->type == SDL_FINGERDOWN) {
        if (sFingerDown) {
            return 0; // (only one of them points)
        }
        sFingerDown = true;
        sFinger = event->tfinger.fingerId;
    } else if (!sFingerDown || (event->tfinger.fingerId != sFinger)) {
        return 0;
    }
    if (event->type == SDL_FINGERUP) {
        sFingerDown = false;
    }
    if (sFingerEvents.size() < 256) {
        sFingerEvents.push_back({ event->type, event->tfinger.x, event->tfinger.y });
    }
    return 0;
}

// What a finger is doing. A menu made for a mouse gets from it what a mouse would do: a short touch is a click, a finger that goes up
// or down scrolls, one that goes sideways pulls a slider, and one that stays shows what a mouse shows that stays: the explanation
enum class Finger { None, Undecided, Click, Clicked, Pull, Scroll, Rest };
Finger sState = Finger::None;
float sStartX, sStartY, sLastY;
Clock::time_point sTouched;

constexpr float kStill = 9.0f;                              // (the menu's pixels: about 1.5 mm)
constexpr auto kRestAfter = std::chrono::milliseconds(450); // as long as Android's long press

void FollowFinger(float width, float height) {
    std::deque<FingerEvent> events;
    {
        std::lock_guard lock(sFingerLock);
        events.swap(sFingerEvents);
    }
    const auto now = Clock::now();
    sPointer.wheel = 0.0f;

    // A click takes three pictures: down, up, and one with the pointer still there
    if (sState == Finger::Click) {
        sPointer.down = false;
        sState = Finger::Clicked;
    } else if (sState == Finger::Clicked) {
        sPointer.there = false;
        sState = Finger::None;
    }

    for (const FingerEvent& event : events) {
        const float x = event.x * width, y = event.y * height;
        switch (event.type) {
            case SDL_FINGERDOWN:
                sState = Finger::Undecided;
                sStartX = x;
                sStartY = sLastY = y;
                sTouched = now;
                sPointer = { x, y, true, false, false, 0.0f };
                break;
            case SDL_FINGERMOTION: {
                const float dx = fabsf(x - sStartX), dy = fabsf(y - sStartY);
                if (((sState == Finger::Undecided) || (sState == Finger::Rest)) && (std::max(dx, dy) > kStill)) {
                    sState = (dx > dy) ? Finger::Pull : Finger::Scroll;
                    sPointer.down = (sState == Finger::Pull);
                }
                if (sState == Finger::Pull) {
                    sPointer.x = x;
                    sPointer.y = y;
                } else if (sState == Finger::Scroll) {
                    // (five lines of text for each turn of a wheel, see ImGui::UpdateMouseWheel)
                    sPointer.wheel += (y - sLastY) / (16.0f * 5.0f);
                }
                sLastY = y;
                break;
            }
            case SDL_FINGERUP:
                if (sState == Finger::Undecided) {
                    sState = Finger::Click;
                    sPointer.down = true;
                } else {
                    sPointer.down = false;
                    sState = (sState == Finger::Pull) ? Finger::Clicked : Finger::None;
                    sPointer.there = (sState == Finger::Clicked);
                }
                break;
            default:
                break;
        }
    }
    if ((sState == Finger::Undecided) && (now - sTouched > kRestAfter)) {
        sState = Finger::Rest;
    }
}

// ---- Words that were asked for (see AskText) -----------------------------------------------------------------------------

std::mutex sTextLock;
std::optional<std::string> sText;
std::function<void(const std::string&)> sAnswer;

// ---- Gamepads --------------------------------------------------------------------------------------------------------

std::vector<SDL_GameController*> Pads() {
    std::vector<SDL_GameController*> pads;
    auto manager = Ship::Context::GetInstance()->GetControlDeck()->GetConnectedPhysicalDeviceManager();
    for (uint8_t port = 0; port < 4; port++) {
        for (const auto& [id, pad] : manager->GetConnectedSDLGamepadsForPort(port)) {
            if ((pad != nullptr) && (std::find(pads.begin(), pads.end(), pad) == pads.end())) {
                pads.push_back(pad);
            }
        }
    }
    return pads;
}

int Buttons(const std::vector<SDL_GameController*>& pads) {
    int buttons = 0;
    for (SDL_GameController* pad : pads) {
        for (int button = 0; button < SDL_CONTROLLER_BUTTON_MAX; button++) {
            if (SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)button) != 0) {
                buttons |= 1 << button;
            }
        }
    }
    return buttons;
}

// The stick that is pushed the furthest, from -1 to 1, without its middle
float Stick(const std::vector<SDL_GameController*>& pads, SDL_GameControllerAxis axis) {
    float most = 0.0f;
    for (SDL_GameController* pad : pads) {
        const float value = SDL_GameControllerGetAxis(pad, axis) / 32767.0f;
        if (fabsf(value) > fabsf(most)) {
            most = value;
        }
    }
    const float past = std::max(0.0f, fabsf(most) - 0.2f) / 0.8f;
    return std::copysign(past * past, most);
}

void FollowPads(const std::vector<SDL_GameController*>& pads, int buttons, float seconds, float width, float height) {
    const auto held = [&](SDL_GameControllerButton button) { return ((buttons >> button) & 1) != 0; };
    const float toX = Stick(pads, SDL_CONTROLLER_AXIS_LEFTX) + (held(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) ? 0.45f : 0.0f) -
                      (held(SDL_CONTROLLER_BUTTON_DPAD_LEFT) ? 0.45f : 0.0f);
    const float toY = Stick(pads, SDL_CONTROLLER_AXIS_LEFTY) + (held(SDL_CONTROLLER_BUTTON_DPAD_DOWN) ? 0.45f : 0.0f) -
                      (held(SDL_CONTROLLER_BUTTON_DPAD_UP) ? 0.45f : 0.0f);
    const float turn = Stick(pads, SDL_CONTROLLER_AXIS_RIGHTY);
    const bool press = held(SDL_CONTROLLER_BUTTON_A);

    if (!sPointer.byStick) {
        if ((toX == 0.0f) && (toY == 0.0f) && (turn == 0.0f) && !press) {
            return;
        }
        // From where a finger was last, or from under the first menu
        if (!sPointer.there && (sState == Finger::None)) {
            sPointer.x = InsetLeft() + 60.0f;
            sPointer.y = 60.0f;
        }
        sPointer.byStick = sPointer.there = true;
        sState = Finger::None;
    }
    const float speed = width * 0.75f; // (across the screen in a little more than a second)
    sPointer.x = std::clamp(sPointer.x + toX * speed * seconds, 0.0f, width - 1.0f);
    sPointer.y = std::clamp(sPointer.y + toY * speed * seconds, 0.0f, height - 1.0f);
    sPointer.down = press;
    sPointer.wheel = -turn * seconds * 12.0f;
}

// ---- The menu --------------------------------------------------------------------------------------------------------

// Calls a method of the app's screen (MobileActivity.java)
template <typename... Args> void TellApp(const char* name, const char* signature, Args... args) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if ((env == nullptr) || (activity == nullptr)) {
        return;
    }
    jclass kind = env->GetObjectClass(activity);
    if (jmethodID method = env->GetMethodID(kind, name, signature)) {
        env->CallVoidMethod(activity, method, args...);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(kind);
    env->DeleteLocalRef(activity);
}

std::shared_ptr<Ship::Gui> TheGui() {
    return Ship::Context::GetInstance()->GetWindow()->GetGui();
}

float sTopRow = 0.0f; // (in the menu's pixels, whatever its size)

float MenuScale() {
    // (not while its slider is being pulled: it would run away from under the finger)
    static float sSize = 0.0f;
    if ((sSize == 0.0f) || !sPointer.down) {
        sSize = std::clamp(CVarGetFloat("gMobile.MenuSize", 1.0f), 0.6f, 1.8f);
    }
    const float scale = gLusUiScale * sSize;
    const float room = Ship::Context::GetInstance()->GetWindow()->GetWidth() - sInsetLeft - sInsetRight;
    return (sTopRow * scale > room) ? room / sTopRow : scale;
}

// The windows that the menu opens: without it they would stay over the picture, and take the game's buttons for themselves
void HideWindows() {
    for (const char* name : { "Input Editor", "Console", "GfxDebuggerWindow", "Advanced Resolution Settings" }) {
        if (auto window = TheGui()->GetGuiWindow(name); (window != nullptr) && window->IsVisible()) {
            window->Hide();
        }
    }
}

void Open() {
    if (sOpen) {
        return;
    }
    sOpen = true;
    sPointer = {};
    sState = Finger::None;
    {
        std::lock_guard lock(sFingerLock);
        sFingerEvents.clear();
    }
    Ship::Context::GetInstance()->GetControlDeck()->BlockGameInput(kBlock);
    TellApp("menuShown", "(Z)V", (jboolean)true);
    SPDLOG_INFO("[mobile] menu opened");
}

void Close() {
    if (!sOpen) {
        return;
    }
    sOpen = false;
    sLettingGo = true;
    TheGui()->ClosePanel();
    HideWindows();
    // While the window for assigning buttons waits for one, it keeps the controls from the game (InputEditorWindow.cpp)
    Ship::Context::GetInstance()->GetControlDeck()->UnblockGameInput(95237929);
    TheGui()->SaveConsoleVariablesNextFrame();
    TellApp("menuShown", "(Z)V", (jboolean)false);
    SPDLOG_INFO("[mobile] menu closed");
}

// After each picture of the game, when it's complete and not shown yet
void OnTop() {
    const auto now = Clock::now();
    const float seconds = std::clamp(std::chrono::duration<float>(now - sLast).count(), 0.0f, 0.1f);
    sLast = now;

    const auto pads = Pads();
    const int buttons = Buttons(pads);

    // Opened and closed with the button on the screen or the system's "back" (both come from the app), with "back" on a gamepad, and
    // with F1 on a keyboard, which shows the PC's own menu bar: that isn't for here
    int closePresses = sClosePresses.exchange(0), backPresses = sBackPresses.exchange(0);
    if (auto assigning = TheGui()->GetGuiWindow("Input Editor"); sOpen && (assigning != nullptr) && assigning->IsVisible()) {
        closePresses = backPresses = 0; // (there they may be the ones that somebody wants to assign to something)
    }
    int systemBacks = sSystemBacks.exchange(0);
    if (!sOpen && ((systemBacks > 0) || (backPresses > 0) || (closePresses > 0)) && ArTable::Back()) {
        systemBacks = backPresses = 0; // (that's what they were for)
    }
    int presses = sMenuPresses.exchange(0) + systemBacks + backPresses;
    if (auto bar = TheGui()->GetMenuBar(); (bar != nullptr) && bar->IsVisible()) {
        bar->Hide();
        presses++;
    }
    if (presses & 1) {
        sOpen ? Close() : Open();
        if (sOpen && (backPresses > 0)) {
            sPointer = { InsetLeft() + 60.0f, 16.0f, true, false, true, 0.0f }; // (on the first menu)
        }
    } else if (sOpen && (closePresses > 0)) {
        Close();
    }

    static int sPicturesSince = 0;
    if (!sWasAway) {
        sPicturesSince = 0;
    } else if (++sPicturesSince > 60) {
        sWasAway = false; // (nothing was there that could pause)
    }

    std::optional<std::string> text;
    {
        std::lock_guard lock(sTextLock);
        text.swap(sText);
    }
    if (text.has_value() && sAnswer) {
        std::exchange(sAnswer, nullptr)(*text);
    }

    if (!sOpen) {
        std::unique_lock lock(sFingerLock);
        sFingerEvents.clear();
        if (sLettingGo && !sFingerDown && (buttons == 0) && !ArTable::Places()) {
            sLettingGo = false;
            lock.unlock();
            Ship::Context::GetInstance()->GetControlDeck()->UnblockGameInput(kBlock);
        }
        return;
    }

    const auto window = Ship::Context::GetInstance()->GetWindow();
    const float scale = MenuScale();
    const float width = window->GetWidth() / scale, height = window->GetHeight() / scale;
    FollowFinger(width, height);
    FollowPads(pads, buttons, seconds, width, height);
    TheGui()->DrawPanel(width, height, sPointer.there ? sPointer.x : -FLT_MAX, sPointer.there ? sPointer.y : -FLT_MAX,
                        sPointer.down, sPointer.wheel, scale, sPointer.byStick);
    if (std::exchange(sCloseAsked, false)) {
        Close();
    }
}

} // namespace

void BeforeWindow() {
    // Hardly anybody ends an app with "Quit": it's swiped away, or Android ends it. The log should be there all the same
    spdlog::flush_every(std::chrono::seconds(5));
    // What the menu here doesn't have, but a PC's settings file may: a window with several players' views, 3D for a TV, the menu bar
    // that a mouse uses. And the post effects' main switch is on: OpenGL ES has the lights only, and those have one of their own
    for (const char* name : { "gCoopSplitscreen", "gStereo3D", "gOpenMenuBar", "gControlNav", "gAdvancedResolution.Enabled", "gLowResMode" }) {
        CVarSetInteger(name, 0);
    }
    CVarSetInteger("gPostFx", 1);
    // The app knows how fine the screen is, and how large its owner wants things to be (MobileActivity.java)
    const char* scale = getenv("STARSHIP_UI_SCALE");
    gLusUiScale = std::clamp((scale != nullptr) ? (float)atof(scale) : 2.0f, 1.0f, 6.0f);
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0"); // (SDL takes the device itself for a joystick that's tilted)
    if (SDL_Init(SDL_INIT_VIDEO) == 0) {
        // (without these, Android gives whatever the device has beyond OpenGL ES 2)
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    }
}

void AfterWindow() {
    SDL_AddEventWatch(WatchEvents, nullptr);
    sLast = Clock::now();
    HideWindows(); // (a PC's settings file may have them open)
    TheGui()->SetOnTop(OnTop);
}

bool MenuOpen() {
    return sOpen;
}

void CloseMenu() {
    sCloseAsked = sOpen;
}

float Stick(int axis) {
    return Stick(Pads(), (SDL_GameControllerAxis)axis);
}

void BlockGame() {
    Ship::Context::GetInstance()->GetControlDeck()->BlockGameInput(kBlock);
    sLettingGo = true;
}

float InsetLeft() {
    return sInsetLeft / MenuScale();
}

float InsetRight() {
    return sInsetRight / MenuScale();
}

float ScreenInset() {
    return std::max(sInsetLeft.load(), sInsetRight.load());
}

void TopRowNeeds(float width) {
    sTopRow = width;
}

void AskText(const std::string& title, const std::string& start, std::function<void(const std::string&)> answer) {
    sAnswer = std::move(answer);
    if (JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv()) {
        jstring words = env->NewStringUTF(title.c_str());
        jstring begin = env->NewStringUTF(start.c_str());
        TellApp("askText", "(Ljava/lang/String;Ljava/lang/String;)V", words, begin);
        env->DeleteLocalRef(words);
        env->DeleteLocalRef(begin);
    }
}

void FingersFly(bool on) {
    TellApp("touchControls", "(Z)V", (jboolean)on);
}

} // namespace Handheld

extern "C" bool Handheld_WasAway(void) {
    return Handheld::sWasAway.exchange(false);
}

// ---- Called by the app (MobileActivity.java), in Android's own thread --------------------------------------------------

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_mobile_MobileActivity_nativeMenu(JNIEnv*, jclass) {
    Handheld::sMenuPresses++;
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_mobile_MobileActivity_nativeBack(JNIEnv*, jclass) {
    Handheld::sSystemBacks++;
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_mobile_MobileActivity_nativeAway(JNIEnv*, jclass) {
    Handheld::sWasAway = true;
    if (const auto log = spdlog::default_logger()) {
        log->flush();
    }
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_mobile_MobileActivity_nativeInsets(JNIEnv*, jclass, jint left,
                                                                                                      jint right) {
    Handheld::sInsetLeft = left;
    Handheld::sInsetRight = right;
}

extern "C" JNIEXPORT void JNICALL Java_io_github_ariamokr_starship_mobile_MobileActivity_nativeText(JNIEnv* env, jclass, jstring text) {
    if (const char* words = env->GetStringUTFChars(text, nullptr)) {
        std::lock_guard lock(Handheld::sTextLock);
        Handheld::sText = words; // (the game's thread takes it from there)
        env->ReleaseStringUTFChars(text, words);
    }
}

#endif
