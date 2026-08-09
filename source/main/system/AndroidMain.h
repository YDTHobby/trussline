/*
    This source file is part of Trussline, a fork of Rigs of Rods.

    Trussline is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.

    Trussline is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with Trussline. If not, see <http://www.gnu.org/licenses/>.
*/

/// @file
/// @brief Access to the Android activity from platform-neutral code.
///
/// Deliberately narrow. Everything the rest of the game needs from the Android
/// host goes through these few functions, so the coupling stays visible and
/// greppable instead of spreading as #ifdefs.

#pragma once

#ifdef __ANDROID__

#include <cstdint>
#include <string>

struct ANativeWindow;
struct android_app;
namespace Ogre { class RenderWindow; }

namespace RoR {

/// Emit a named Android system-trace slice. These are cheap no-ops unless an
/// atrace/Perfetto session has enabled application tracing.
void AndroidTraceBegin(const char* name);
void AndroidTraceEnd();

class AndroidTraceScope
{
public:
    explicit AndroidTraceScope(const char* name) { AndroidTraceBegin(name); }
    ~AndroidTraceScope() { AndroidTraceEnd(); }

private:
    AndroidTraceScope(const AndroidTraceScope&);
    AndroidTraceScope& operator=(const AndroidTraceScope&);
};

/// The surface OGRE's Vulkan RenderSystem builds its swapchain from.
/// NULL between APP_CMD_TERM_WINDOW and the next APP_CMD_INIT_WINDOW, so
/// callers must handle that rather than caching it.
ANativeWindow* AndroidGetNativeWindow();

/// The GameActivity app state, for code that needs the asset manager or the
/// activity itself.
android_app* AndroidGetApp();

/// Drain pending activity events. Must be called regularly from the render
/// loop or the activity will ANR.
/// @param timeout_ms 0 to poll, -1 to block until an event arrives.
void AndroidPumpEvents(int timeout_ms);

/// GameActivity input snapshot consumed by InputEngine on the game thread.
/// Continuous axes/buttons remain active while held; one-shot actions are
/// cleared by AndroidConsumeInputState() after one frame.
struct AndroidInputState
{
    float accelerate = 0.0f;
    float brake = 0.0f;
    float steer_left = 0.0f;
    float steer_right = 0.0f;
    float starter = 0.0f;
    float horn = 0.0f;
    float camera_rotate_left = 0.0f;
    float camera_rotate_right = 0.0f;
    float camera_rotate_up = 0.0f;
    float camera_rotate_down = 0.0f;
    float toggle_contact = 0.0f;
    float parking_brake = 0.0f;
    float toggle_hud_stats = 0.0f;
    float toggle_perf_stats = 0.0f;
    float camera_change = 0.0f;
    float camera_reset = 0.0f;
    float camera_lookback = 0.0f;
    float survey_map = 0.0f;
    float pause_menu = 0.0f;
    float blink_left = 0.0f;
    float blink_right = 0.0f;
    float shift_down = 0.0f;
    float shift_up = 0.0f;
};

void AndroidConsumeInputState(AndroidInputState& out_state);

/// Current GameActivity touch snapshot. All active pointers are retained for
/// contextual controls; primary_x/y also preserve the last released position
/// so Dear ImGui receives a well-formed mouse-up at the tap location.
struct AndroidTouchPoint
{
    int32_t id = -1;
    float x = 0.0f;
    float y = 0.0f;
};

struct AndroidTouchState
{
    static const int MAX_TOUCH_POINTS = 8;
    AndroidTouchPoint points[MAX_TOUCH_POINTS];
    int count = 0;
    int32_t primary_id = -1;
    float primary_x = 0.0f;
    float primary_y = 0.0f;
    bool primary_down = false;
    bool primary_pressed = false;
    bool primary_released = false;
    bool has_position = false;
};

void AndroidGetTouchState(AndroidTouchState& out_state);

/// A platform-neutral input event selected by the Android touch overlay. The
/// event_id is an opaque value to the platform layer; InputEngine validates it
/// against its own abstract-action enum before applying it. Keeping this as a
/// flat batch lets contextual layouts drive trucks, machinery, aircraft and
/// boats without teaching GameActivity about simulation types.
struct AndroidMappedInputEvent
{
    int32_t event_id = -1;
    float value = 0.0f;
};

/// Replace the complete touch-overlay event batch for the next frame.
void AndroidSetTouchInputEvents(const AndroidMappedInputEvent* events, int count);

/// Copy the current touch-overlay event batch. Returns the number copied.
int AndroidGetTouchInputEvents(AndroidMappedInputEvent* out_events, int capacity);

/// Suppress Dear ImGui's single-pointer mouse adapter while the raw
/// multi-touch driving overlay owns the gesture. Menus restore it immediately.
void AndroidSetTouchOverlayCapturing(bool capturing);
bool AndroidIsTouchOverlayCapturing();


/// Full editable text state supplied by Game Text Input. Selection offsets use
/// the same byte-oriented UTF-8 state passed to GameActivity.
struct AndroidTextInputState
{
    std::string text;
    int32_t selection_start = 0;
    int32_t selection_end = 0;
};

/// Start or stop an Android IME session for the currently focused game field.
void AndroidSetTextInputActive(bool active, const AndroidTextInputState& initial_state);

/// Retrieve a changed IME state once. Returns false when it still matches the
/// state last supplied or consumed by the game.
bool AndroidConsumeTextInputState(AndroidTextInputState& out_state);

/// Current raw Android key level after Paddleboat has consumed controller
/// events. Used by UI adapters for physical keyboard navigation/modifiers.
bool AndroidIsKeyDown(int32_t android_keycode);

struct AndroidGamepadUiState
{
    bool connected = false;
    float activate = 0.0f;
    float cancel = 0.0f;
    float input = 0.0f;
    float menu = 0.0f;
    float dpad_left = 0.0f;
    float dpad_right = 0.0f;
    float dpad_up = 0.0f;
    float dpad_down = 0.0f;
    float stick_left = 0.0f;
    float stick_right = 0.0f;
    float stick_up = 0.0f;
    float stick_down = 0.0f;
    float focus_previous = 0.0f;
    float focus_next = 0.0f;
};

/// Standardized Paddleboat controls for Dear ImGui navigation.
void AndroidGetGamepadUiState(AndroidGamepadUiState& out_state);

enum class AndroidControllerAction : int32_t
{
    NONE = 0,
    ACCELERATE,
    BRAKE,
    STARTER,
    IGNITION,
    PARKING_BRAKE,
    VEHICLE_HUD,
    CAMERA_CYCLE,
    CAMERA_RESET,
    BLINK_LEFT,
    BLINK_RIGHT,
    SURVEY_MAP,
    PAUSE_MENU,
    SHIFT_DOWN,
    SHIFT_UP,
    HORN,
    LOOKBACK,
    COUNT
};

int AndroidGetControllerButtonCount();
const char* AndroidGetControllerButtonName(int button_index);
const char* AndroidGetControllerActionName(AndroidControllerAction action);
AndroidControllerAction AndroidGetControllerBinding(int button_index);
void AndroidSetControllerBinding(int button_index, AndroidControllerAction action);
void AndroidResetControllerBindings();

/// Register the main OGRE window for GameActivity surface lifecycle events.
/// The pointer remains owned by OGRE. Passing nullptr unregisters it.
void AndroidSetRenderWindow(Ogre::RenderWindow* render_window);

/// Block the game thread while GameActivity has no ANativeWindow. Returns
/// false only when the activity is being destroyed instead of resumed.
bool AndroidWaitForWindow();

/// Current dimensions of the ANativeWindow, which are NOT fixed for the life of
/// the surface - they settle after the activity is laid out, and change again on
/// rotation or multi-window resize. Returns false when there is no window.
bool AndroidGetWindowSize(int& out_width, int& out_height);

/// Set the render scale for dynamic resolution (0.4 .. 1.0).
///
/// This resizes the *surface buffer*, not an offscreen target: the display
/// controller then scales the smaller buffer up to the panel for free. That is
/// what makes DRS payable here at all - the conventional "render to an RTT and
/// blit back" design is the extra full-screen bandwidth pass ROADMAP 6.1 rules
/// out on a tiler, and is why V-129 deferred this. `ANativeWindow_getWidth`
/// reports the buffer geometry afterwards, so `main.cpp`'s existing per-frame
/// size poll picks the change up and resizes the swapchain with no new plumbing.
///
/// Returns false if the window is not available or the request was a no-op.
bool AndroidSetRenderScale(float scale);

/// The scale currently applied by `AndroidSetRenderScale`, 1.0 when unscaled.
///
/// Touch events arrive in *display* pixels regardless of buffer size, so every
/// consumer that works in render-target coordinates has to divide by this.
float AndroidGetRenderScale();

/// True once the activity has asked to be destroyed. The render loop must check
/// this and exit; GameActivity will otherwise kill the process outright, giving
/// no chance to save state or shut subsystems down cleanly.
bool AndroidShouldQuit();

/// True when the previous process saved a session while losing its window but
/// never returned to consume it. Used only to recover Android background kills.
bool AndroidHasPendingSessionRestore();

/// Create or remove the private process-death restore marker.
bool AndroidSetPendingSessionRestore(bool pending);

/// Returns true once after a TERM_WINDOW/INIT_WINDOW pair in this process.
/// A normal hot resume consumes the marker so the next cold start stays in menu.
bool AndroidConsumeWindowRestored();

/// The app's private writable storage (`/data/data/<pkg>/files`). Not reachable
/// by `adb push` without root, so it is where the game *writes*, not where
/// content is delivered. NULL if GameActivity is not hosting us.
const char* AndroidGetInternalDataPath();

/// The app's external files directory
/// (`/sdcard/Android/data/<pkg>/files`). Still app-private and still removed on
/// uninstall. Production content does not use this path: TrusslineActivity
/// installs bundled data into internal storage before native startup. This
/// accessor remains for future platform services and diagnostics. NULL if
/// GameActivity is not hosting us.
const char* AndroidGetExternalDataPath();

/// Send stdout and stderr to logcat. Without this, anything printed before
/// OGRE's log exists - assertions, third-party library complaints, early
/// startup failures - is discarded by the platform with no trace.
void AndroidRedirectStdioToLogcat();

/// Open the system document picker so the player can install a mod bundle
/// (ROADMAP 8.3). Returns false if the request could not be handed to the
/// activity at all; a *user* cancelling is a normal result reported later
/// through `AndroidPollModInstall`.
///
/// This is the only mod delivery path on Android (D-111). The internal data
/// path above is exactly why: the mods directory lives inside it, and a player
/// has no way to put a file there themselves.
bool AndroidRequestModInstall();

/// Outcome of a mod install request.
enum class AndroidModInstallState
{
    NONE,       //!< Nothing pending and nothing new to report.
    INSTALLED,  //!< A bundle landed in the mods directory; `path` is set.
    FAILED,     //!< Refused or errored; `message` explains it to the player.
    CANCELLED,  //!< The player dismissed the picker. Not an error; say nothing.
};

/// Consume the result of the last `AndroidRequestModInstall`, if one has
/// arrived. Returns NONE when there is nothing to report, and clears the slot
/// so a result is delivered exactly once.
///
/// Polled rather than pushed: the JNI callback arrives on a worker thread the
/// game knows nothing about, and a poll keeps that thread out of the game's
/// data structures entirely. The caller is the UI, which runs every frame
/// anyway, so the latency is one frame.
AndroidModInstallState AndroidPollModInstall(std::string& out_path, std::string& out_message);

} // namespace RoR

#endif // __ANDROID__
