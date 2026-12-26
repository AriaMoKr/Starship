#pragma once

// The player's room behind the app's own pictures (AR), on headsets that offer XR_FB_passthrough, like the Quest 3. It
// needs nothing but OpenXR, so a PC can use it with a simulated headset.
//
// The app never gets to see the cameras' pictures: it hands in a stand-in layer, and the headset puts the room there.
//
// - Android: without this line in the manifest the headset doesn't offer the extension:
//   <uses-feature android:name="com.oculus.feature.PASSTHROUGH" android:required="false" />
//   No permission is needed, and the player isn't asked anything.
// - xrCreateInstance: enable kExtension, and kResumedExtension when that's offered too.
// - After xrCreateSession: Create(). False means that this headset can't do it. Nothing is switched on yet.
// - Every event: HandleEvent().
// - Every frame: Show(true or false). When Layer() isn't null, it goes to xrEndFrame as the first layer (the rearmost),
//   with environmentBlendMode still OPAQUE.
// - Until Ready() is true the cameras are still starting (Meta: a few hundred milliseconds). The layer has to be handed
//   in all the same, or the room never arrives, but the app's picture in front has to stay without holes: they'd be
//   black.
// - Before xrDestroySession: Destroy(). (There is no destructor that would do it.)
//
// All of it belongs on one thread, and HandleEvent() not between Layer() and xrEndFrame.

#include <openxr/openxr.h>

#include <cstdarg>
#include <cstdio>

namespace VR {

class Passthrough {
  public:
    static constexpr const char* kExtension = XR_FB_PASSTHROUGH_EXTENSION_NAME;
    // The headset says when the room can be seen
    static constexpr const char* kResumedExtension = XR_META_PASSTHROUGH_LAYER_RESUMED_EVENT_EXTENSION_NAME;

    using Log = void (*)(bool error, const char* text);

    // hasResumedEvent: kResumedExtension was enabled as well
    bool Create(XrInstance theInstance, XrSystemId systemId, XrSession theSession, bool hasResumedEvent,
                Log theLog = nullptr) {
        Destroy();
        instance = theInstance;
        session = theSession;
        resumedEvent = hasResumedEvent;
        log = theLog;
        // (The functions are only there when the extension was enabled)
        usable = Fetch("xrCreatePassthroughFB", createRoom) && Fetch("xrDestroyPassthroughFB", destroyRoom) &&
                 Fetch("xrPassthroughStartFB", startRoom) && Fetch("xrPassthroughPauseFB", pauseRoom) &&
                 Fetch("xrCreatePassthroughLayerFB", createLayer) &&
                 Fetch("xrDestroyPassthroughLayerFB", destroyLayer) &&
                 Fetch("xrPassthroughLayerResumeFB", resumeLayer) && Fetch("xrPassthroughLayerPauseFB", pauseLayer) &&
                 HeadsetCan(systemId);
        return usable;
    }

    void Destroy() {
        DestroyRoom();
        *this = Passthrough{};
    }

    // False: this headset can't show the room, or it failed for good. Destroy() and Create() would try again
    bool Available() const {
        return usable;
    }

    // May be called for every frame, it only does something when something changes. While it's off the cameras rest
    void Show(bool on) {
        if (!usable) {
            return;
        }
        if (!on) {
            Pause();
            failures = framesToWait = 0;
        } else if (running && stage == Stage::Off) {
            if (framesToWait > 0) {
                framesToWait--;
            } else {
                Start();
            }
        } else if (stage == Stage::Starting && visible) {
            // The event says when the room is there. This is for headsets without it, and in case it never comes
            if (++frames >= (resumedEvent ? kFramesPatience : kFramesWithoutEvent)) {
                Say(resumedEvent, "The room: %s after %d frames", resumedEvent ? "no word from the headset" : "on",
                    frames);
                stage = Stage::Shown;
            }
        }
    }

    // The room as a layer for xrEndFrame, or null while there is none. It stays valid until the next Show()
    const XrCompositionLayerBaseHeader* Layer() const {
        return (stage == Stage::Off) ? nullptr : (const XrCompositionLayerBaseHeader*)&roomLayer;
    }

    // The player sees the room now, so the app's picture can have holes
    bool Ready() const {
        return stage == Stage::Shown && !disturbed;
    }

    void HandleEvent(const XrEventDataBuffer& event) {
        if (!usable) {
            return;
        }
        switch (event.type) {
            case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED:
                SessionState(reinterpret_cast<const XrEventDataSessionStateChanged&>(event).state);
                break;
            case XR_TYPE_EVENT_DATA_PASSTHROUGH_LAYER_RESUMED_META:
                if (stage == Stage::Starting &&
                    reinterpret_cast<const XrEventDataPassthroughLayerResumedMETA&>(event).layer == layer) {
                    Say(false, "The room: on after %d frames", frames);
                    stage = Stage::Shown;
                    disturbed = false;
                    failures = 0;
                }
                break;
            case XR_TYPE_EVENT_DATA_PASSTHROUGH_STATE_CHANGED_FB:
                RoomState(reinterpret_cast<const XrEventDataPassthroughStateChangedFB&>(event).flags);
                break;
            default:
                break;
        }
    }

  private:
    // Off: nothing runs. Starting: running, but the headset hasn't shown it yet
    enum class Stage { Off, Starting, Shown };

    // How long to wait, in frames the player can see: without the event (0.7 s at 72 Hz), and when it stays out (3 s)
    static constexpr int kFramesWithoutEvent = 50;
    static constexpr int kFramesPatience = 220;
    // After a failure: when to try again, and how often
    static constexpr int kFramesUntilRetry = 72;
    static constexpr int kMaxFailures = 5;

    template <typename T> bool Fetch(const char* name, T& function) {
        return XR_SUCCEEDED(xrGetInstanceProcAddr(instance, name, (PFN_xrVoidFunction*)&function)) &&
               function != nullptr;
    }

    bool HeadsetCan(XrSystemId systemId) {
        // The newer way to ask, and the older one for headsets that only know that
        XrSystemPassthroughPropertiesFB older{};
        older.type = XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES_FB;
        XrSystemPassthroughProperties2FB newer{};
        newer.type = XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES2_FB;
        newer.next = &older;
        XrSystemProperties properties{};
        properties.type = XR_TYPE_SYSTEM_PROPERTIES;
        properties.next = &newer;
        return XR_SUCCEEDED(xrGetSystemProperties(instance, systemId, &properties)) &&
               ((newer.capabilities & XR_PASSTHROUGH_CAPABILITY_BIT_FB) != 0 || older.supportsPassthrough == XR_TRUE);
    }

    // Both are made paused, so that VR doesn't pay for them, and only when the room is wanted for the first time
    bool MakeRoom() {
        if (layer != XR_NULL_HANDLE) {
            return true;
        }
        XrPassthroughCreateInfoFB roomInfo{};
        roomInfo.type = XR_TYPE_PASSTHROUGH_CREATE_INFO_FB;
        if (room == XR_NULL_HANDLE && !Check(createRoom(session, &roomInfo, &room), "xrCreatePassthroughFB")) {
            room = XR_NULL_HANDLE;
            return false;
        }
        XrPassthroughLayerCreateInfoFB layerInfo{};
        layerInfo.type = XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB;
        layerInfo.passthrough = room;
        layerInfo.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB;
        if (!Check(createLayer(session, &layerInfo, &layer), "xrCreatePassthroughLayerFB")) {
            layer = XR_NULL_HANDLE;
            return false;
        }
        roomLayer.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; // (0 isn't allowed here)
        roomLayer.space = XR_NULL_HANDLE;                                      // (it is everywhere)
        roomLayer.layerHandle = layer;
        return true;
    }

    void DestroyRoom() {
        // The layer before what it belongs to
        if (layer != XR_NULL_HANDLE) {
            destroyLayer(layer);
            layer = XR_NULL_HANDLE;
        }
        if (room != XR_NULL_HANDLE) {
            destroyRoom(room);
            room = XR_NULL_HANDLE;
        }
        stage = Stage::Off;
    }

    void Start() {
        frames = 0;
        disturbed = false;
        if (MakeRoom() && Check(startRoom(room), "xrPassthroughStartFB")) {
            stage = Stage::Starting;
            if (Check(resumeLayer(layer), "xrPassthroughLayerResumeFB")) {
                return;
            }
            Pause();
        }
        framesToWait = kFramesUntilRetry;
        if (visible && ++failures >= kMaxFailures) {
            Say(true, "The room: given up");
            usable = false;
        }
    }

    void Pause() {
        if (stage != Stage::Off) {
            stage = Stage::Off;
            Check(pauseLayer(layer), "xrPassthroughLayerPauseFB");
            Check(pauseRoom(room), "xrPassthroughPauseFB");
        }
    }

    void SessionState(XrSessionState state) {
        visible = state == XR_SESSION_STATE_VISIBLE || state == XR_SESSION_STATE_FOCUSED;
        switch (state) {
            case XR_SESSION_STATE_READY:
                running = true;
                break;
            case XR_SESSION_STATE_IDLE:
            case XR_SESSION_STATE_STOPPING:
                // The headset was taken off. Show() starts the cameras again when the player is back
                Pause();
                running = false;
                break;
            case XR_SESSION_STATE_EXITING:
            case XR_SESSION_STATE_LOSS_PENDING:
                stage = Stage::Off;
                running = false;
                break;
            default:
                break;
        }
    }

    void RoomState(XrPassthroughStateChangedFlagsFB flags) {
        if ((flags & XR_PASSTHROUGH_STATE_CHANGED_NON_RECOVERABLE_ERROR_BIT_FB) != 0) {
            Say(true, "The room: the headset can't show it any more");
            DestroyRoom();
            usable = false;
        } else if ((flags & XR_PASSTHROUGH_STATE_CHANGED_REINIT_REQUIRED_BIT_FB) != 0) {
            Say(false, "The room: has to be set up again");
            DestroyRoom(); // (the next Show() does it)
        } else if ((flags & XR_PASSTHROUGH_STATE_CHANGED_RESTORED_ERROR_BIT_FB) != 0) {
            Say(false, "The room: works again");
            disturbed = false;
        } else if ((flags & XR_PASSTHROUGH_STATE_CHANGED_RECOVERABLE_ERROR_BIT_FB) != 0) {
            Say(true, "The room: disturbed, the headset is trying to get it back");
            disturbed = true;
        }
    }

    bool Check(XrResult result, const char* what) {
        // (UNEXPECTED_STATE: it already ran, or already rested)
        if (XR_SUCCEEDED(result) || result == XR_ERROR_UNEXPECTED_STATE_PASSTHROUGH_FB) {
            return true;
        }
        char name[XR_MAX_RESULT_STRING_SIZE] = {};
        xrResultToString(instance, result, name);
        Say(true, "%s failed: %s (%d)", what, name, (int)result);
        return false;
    }

    void Say(bool error, const char* format, ...) {
        if (log != nullptr) {
            char text[256];
            va_list args;
            va_start(args, format);
            vsnprintf(text, sizeof(text), format, args);
            va_end(args);
            log(error, text);
        }
    }

    XrInstance instance = XR_NULL_HANDLE;
    XrSession session = XR_NULL_HANDLE;
    Log log = nullptr;
    PFN_xrCreatePassthroughFB createRoom = nullptr;
    PFN_xrDestroyPassthroughFB destroyRoom = nullptr;
    PFN_xrPassthroughStartFB startRoom = nullptr;
    PFN_xrPassthroughPauseFB pauseRoom = nullptr;
    PFN_xrCreatePassthroughLayerFB createLayer = nullptr;
    PFN_xrDestroyPassthroughLayerFB destroyLayer = nullptr;
    PFN_xrPassthroughLayerResumeFB resumeLayer = nullptr;
    PFN_xrPassthroughLayerPauseFB pauseLayer = nullptr;

    XrPassthroughFB room = XR_NULL_HANDLE;
    XrPassthroughLayerFB layer = XR_NULL_HANDLE;
    XrCompositionLayerPassthroughFB roomLayer = { XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB, nullptr, 0, XR_NULL_HANDLE,
                                                  XR_NULL_HANDLE };

    bool usable = false;
    bool resumedEvent = false;
    bool running = true;    // the session (when Create() comes late, there was no event for that)
    bool visible = true;    // the app's pictures
    bool disturbed = false; // an error the headset hopes to get over
    Stage stage = Stage::Off;
    int frames = 0;       // since the start
    int framesToWait = 0; // after a failure
    int failures = 0;
};

} // namespace VR
