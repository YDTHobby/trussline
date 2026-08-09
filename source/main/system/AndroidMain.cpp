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
/// @brief Android entry point. GameActivity calls android_main(); we defer to main().
///
/// There is no executable on Android. The OS starts a Java Activity whose
/// process dlopen()s libRoR.so, and GameActivity then calls android_main() on a
/// dedicated thread. Blocking in here is fine and expected - it is not the UI
/// thread - which is what lets RoR's existing main() run unchanged.
///
/// Keeping one startup sequence for both platforms is deliberate. The whole
/// value of the desktop reference build is that Android behaviour can be
/// compared against it, and a forked startup path would let the two drift in
/// exactly the place that is hardest to debug.

#ifdef __ANDROID__

#include "AndroidMain.h"

#include <OgreRenderWindow.h>

#include <android/log.h>
#include <android/input.h>
#include <android/native_window.h>
#include <android/sensor.h>
#include <android/trace.h>

#ifdef ROR_HAVE_GAME_ACTIVITY
#    include <game-activity/native_app_glue/android_native_app_glue.h>
#endif
#ifdef ROR_HAVE_PADDLEBOAT
#    include <paddleboat/paddleboat.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cerrno>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

extern "C" int main(int argc, char* argv[]);

namespace {

ANativeWindow* g_native_window = nullptr;
Ogre::RenderWindow* g_render_window = nullptr;

#ifdef ROR_HAVE_GAME_ACTIVITY
android_app* g_app = nullptr;
bool         g_window_ready = false;
bool         g_window_was_lost = false;
bool         g_window_restored = false;

struct AndroidVehicleControls
{
    float analog_accelerate = 0.0f;
    float analog_brake = 0.0f;
    float analog_steer = 0.0f;
    float camera_x = 0.0f;
    float camera_y = 0.0f;
    float accelerate = 0.0f;
    float brake = 0.0f;
    float steer_left = 0.0f;
    float steer_right = 0.0f;
    float starter = 0.0f;
    float horn = 0.0f;
    bool controller_starter = false;
    bool toggle_contact_pulse = false;
    bool parking_brake_pulse = false;
    bool toggle_hud_stats_pulse = false;
    bool toggle_perf_stats_pulse = false;
    bool camera_change_pulse = false;
    bool camera_reset_pulse = false;
    bool camera_lookback_pulse = false;
    bool survey_map_pulse = false;
    bool pause_menu_pulse = false;
    bool blink_left_pulse = false;
    bool blink_right_pulse = false;
    bool shift_down_pulse = false;
    bool shift_up_pulse = false;
    unsigned int logged_active_mask = 0;
    std::set<int32_t> pressed_keys;
};

AndroidVehicleControls g_vehicle_controls;
std::map<int32_t, RoR::AndroidTouchPoint> g_touch_points;
int32_t g_primary_touch_id = -1;
float g_last_touch_x = 0.0f;
float g_last_touch_y = 0.0f;
bool g_has_touch_position = false;
bool g_touch_pressed_this_pump = false;
bool g_touch_released_this_pump = false;
bool g_text_input_active = false;
RoR::AndroidTextInputState g_last_text_input_state;
std::vector<RoR::AndroidMappedInputEvent> g_touch_input_events;
bool g_touch_overlay_capturing = false;
// The accelerometer stream is gone with tilt steering. It had exactly one
// consumer - AndroidGetTiltSteering - and ran at 60 Hz for the whole session
// whether or not that scheme was selected. Steering is now a touch pad that
// materialises under the thumb, so no sensor is involved.

float ClampUnit(float value)
{
    return std::max(0.0f, std::min(value, 1.0f));
}

float ApplyStickDeadzone(float value)
{
    const float deadzone = 0.15f;
    const float magnitude = std::fabs(value);
    if (magnitude <= deadzone)
        return 0.0f;
    return std::copysign(std::min((magnitude - deadzone) / (1.0f - deadzone), 1.0f), value);
}

bool IsPressed(int32_t first, int32_t second)
{
    return g_vehicle_controls.pressed_keys.count(first) != 0 ||
        g_vehicle_controls.pressed_keys.count(second) != 0;
}

void RecomputeVehicleControls()
{
    const bool digital_accelerate = g_vehicle_controls.pressed_keys.count(AKEYCODE_W) != 0 ||
        g_vehicle_controls.pressed_keys.count(AKEYCODE_BUTTON_R2) != 0;
    const bool digital_brake = g_vehicle_controls.pressed_keys.count(AKEYCODE_S) != 0 ||
        g_vehicle_controls.pressed_keys.count(AKEYCODE_BUTTON_L2) != 0;
    const bool digital_left = g_vehicle_controls.pressed_keys.count(AKEYCODE_A) != 0;
    const bool digital_right = g_vehicle_controls.pressed_keys.count(AKEYCODE_D) != 0;

    g_vehicle_controls.accelerate = std::max(
        g_vehicle_controls.analog_accelerate, digital_accelerate ? 1.0f : 0.0f);
    g_vehicle_controls.brake = std::max(
        g_vehicle_controls.analog_brake, digital_brake ? 1.0f : 0.0f);
    g_vehicle_controls.steer_left = std::max(
        ClampUnit(-g_vehicle_controls.analog_steer), digital_left ? 1.0f : 0.0f);
    g_vehicle_controls.steer_right = std::max(
        ClampUnit(g_vehicle_controls.analog_steer), digital_right ? 1.0f : 0.0f);
    g_vehicle_controls.starter =
        (g_vehicle_controls.controller_starter || IsPressed(AKEYCODE_BUTTON_A, AKEYCODE_ENTER)) ? 1.0f : 0.0f;

    const unsigned int active_mask =
        (g_vehicle_controls.accelerate > 0.01f ? 1u : 0u) |
        (g_vehicle_controls.brake > 0.01f ? 2u : 0u) |
        (g_vehicle_controls.steer_left > 0.01f ? 4u : 0u) |
        (g_vehicle_controls.steer_right > 0.01f ? 8u : 0u) |
        (g_vehicle_controls.starter > 0.5f ? 16u : 0u);
    if (active_mask != g_vehicle_controls.logged_active_mask)
    {
        __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                "temporary vehicle controls: accelerate=%.3f brake=%.3f left=%.3f right=%.3f contact=%.0f starter=%.0f park=%.0f",
                g_vehicle_controls.accelerate, g_vehicle_controls.brake,
                g_vehicle_controls.steer_left, g_vehicle_controls.steer_right,
                g_vehicle_controls.toggle_contact_pulse ? 1.0f : 0.0f, g_vehicle_controls.starter,
                g_vehicle_controls.parking_brake_pulse ? 1.0f : 0.0f);
        g_vehicle_controls.logged_active_mask = active_mask;
    }
}

bool IsVehicleControlKey(int32_t keycode)
{
    switch (keycode)
    {
    case AKEYCODE_DPAD_UP:
    case AKEYCODE_DPAD_DOWN:
    case AKEYCODE_DPAD_LEFT:
    case AKEYCODE_DPAD_RIGHT:
    case AKEYCODE_W:
    case AKEYCODE_A:
    case AKEYCODE_S:
    case AKEYCODE_D:
    case AKEYCODE_BUTTON_L2:
    case AKEYCODE_BUTTON_R2:
    case AKEYCODE_BUTTON_START:
    case AKEYCODE_BUTTON_SELECT:
    case AKEYCODE_BUTTON_A:
    case AKEYCODE_BUTTON_B:
    case AKEYCODE_BUTTON_X:
    case AKEYCODE_BUTTON_Y:
    case AKEYCODE_BUTTON_L1:
    case AKEYCODE_BUTTON_R1:
    case AKEYCODE_BUTTON_THUMBL:
    case AKEYCODE_BUTTON_THUMBR:
    case AKEYCODE_X:
    case AKEYCODE_ENTER:
    case AKEYCODE_P:
    case AKEYCODE_T:
    case AKEYCODE_F:
        return true;
    default:
        return false;
    }
}

void ResetVehicleControls()
{
    g_vehicle_controls = AndroidVehicleControls();
    __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
            "temporary vehicle controls reset on focus/window loss");
}

void ResetTouchState()
{
    g_touch_points.clear();
    g_primary_touch_id = -1;
}

void UpdateTouchPointer(const GameActivityPointerAxes& pointer)
{
    RoR::AndroidTouchPoint& point = g_touch_points[pointer.id];
    point.id = pointer.id;
    // Touches are reported in display pixels, but everything downstream works in
    // render-target pixels - which are smaller whenever dynamic resolution has
    // shrunk the surface buffer. Without this the whole touch UI silently drifts
    // off its own controls the moment DRS engages.
    const float rs = RoR::AndroidGetRenderScale();
    point.x = GameActivityPointerAxes_getX(&pointer) * rs;
    point.y = GameActivityPointerAxes_getY(&pointer) * rs;
    if (pointer.id == g_primary_touch_id)
    {
        g_last_touch_x = point.x;
        g_last_touch_y = point.y;
        g_has_touch_position = true;
    }
}

void ProcessTouchEvent(const GameActivityMotionEvent& event)
{
    const int32_t action = event.action & AMOTION_EVENT_ACTION_MASK;
    const int32_t action_index = (event.action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
        AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

    if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_OUTSIDE)
    {
        g_touch_released_this_pump = g_primary_touch_id >= 0;
        ResetTouchState();
        __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "touch sequence cancelled");
        return;
    }

    for (uint32_t i = 0; i < event.pointerCount; ++i)
        UpdateTouchPointer(event.pointers[i]);

    if ((action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_POINTER_DOWN) &&
        action_index >= 0 && static_cast<uint32_t>(action_index) < event.pointerCount)
    {
        const GameActivityPointerAxes& pointer = event.pointers[action_index];
        if (g_primary_touch_id < 0)
        {
            g_primary_touch_id = pointer.id;
            UpdateTouchPointer(pointer);
            g_touch_pressed_this_pump = true;
        }
        __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                "touch down: id=%d active=%zu", pointer.id, g_touch_points.size());
    }
    else if ((action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_POINTER_UP) &&
        action_index >= 0 && static_cast<uint32_t>(action_index) < event.pointerCount)
    {
        const int32_t released_id = event.pointers[action_index].id;
        const bool released_primary = released_id == g_primary_touch_id;
        g_touch_points.erase(released_id);
        if (released_primary)
        {
            g_touch_released_this_pump = true;
            g_primary_touch_id = g_touch_points.empty() ? -1 : g_touch_points.begin()->first;
            if (g_primary_touch_id >= 0)
            {
                const RoR::AndroidTouchPoint& next = g_touch_points[g_primary_touch_id];
                g_last_touch_x = next.x;
                g_last_touch_y = next.y;
            }
        }
        __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                "touch up: id=%d active=%zu", released_id, g_touch_points.size());
    }
}

#ifdef ROR_HAVE_PADDLEBOAT
bool g_paddleboat_initialized = false;
std::mutex g_paddleboat_mutex;
int32_t g_active_controller_index = -1;
uint32_t g_previous_controller_buttons = 0;
uint64_t g_enabled_controller_axes = 0;
RoR::AndroidGamepadUiState g_gamepad_ui_state;
static const int CONTROLLER_BUTTON_COUNT = 22;
RoR::AndroidControllerAction g_controller_bindings[CONTROLLER_BUTTON_COUNT];

const char* const CONTROLLER_BUTTON_NAMES[CONTROLLER_BUTTON_COUNT] = {
    "D-pad Up", "D-pad Left", "D-pad Down", "D-pad Right",
    "A / Cross", "B / Circle", "X / Square", "Y / Triangle",
    "L1 / LB", "L2 / LT", "L3 / Left stick", "R1 / RB",
    "R2 / RT", "R3 / Right stick", "Select / View", "Start / Menu",
    "System", "Touchpad", "Aux 1", "Aux 2", "Aux 3", "Aux 4"
};

const char* const CONTROLLER_ACTION_NAMES[] = {
    "Unassigned", "Accelerate", "Brake", "Starter", "Ignition",
    "Parking brake", "Vehicle HUD", "Cycle camera", "Reset camera",
    "Left indicator", "Right indicator", "Survey map", "Pause menu",
    "Shift down", "Shift up", "Horn", "Look back"
};

void SetDefaultControllerBindings()
{
    std::fill(g_controller_bindings,
            g_controller_bindings + CONTROLLER_BUTTON_COUNT,
            RoR::AndroidControllerAction::NONE);
    g_controller_bindings[0] = RoR::AndroidControllerAction::CAMERA_CYCLE;
    g_controller_bindings[1] = RoR::AndroidControllerAction::BLINK_LEFT;
    g_controller_bindings[2] = RoR::AndroidControllerAction::CAMERA_RESET;
    g_controller_bindings[3] = RoR::AndroidControllerAction::BLINK_RIGHT;
    g_controller_bindings[4] = RoR::AndroidControllerAction::STARTER;
    g_controller_bindings[5] = RoR::AndroidControllerAction::PARKING_BRAKE;
    g_controller_bindings[6] = RoR::AndroidControllerAction::IGNITION;
    g_controller_bindings[7] = RoR::AndroidControllerAction::VEHICLE_HUD;
    g_controller_bindings[8] = RoR::AndroidControllerAction::SHIFT_DOWN;
    g_controller_bindings[9] = RoR::AndroidControllerAction::BRAKE;
    g_controller_bindings[10] = RoR::AndroidControllerAction::HORN;
    g_controller_bindings[11] = RoR::AndroidControllerAction::SHIFT_UP;
    g_controller_bindings[12] = RoR::AndroidControllerAction::ACCELERATE;
    g_controller_bindings[13] = RoR::AndroidControllerAction::LOOKBACK;
    g_controller_bindings[14] = RoR::AndroidControllerAction::SURVEY_MAP;
    g_controller_bindings[15] = RoR::AndroidControllerAction::PAUSE_MENU;
}

std::string GetControllerMappingPath()
{
    if (g_app == nullptr || g_app->activity == nullptr ||
        g_app->activity->internalDataPath == nullptr)
        return std::string();
    return std::string(g_app->activity->internalDataPath) + "/controller.map";
}

void SaveControllerBindings()
{
    const std::string path = GetControllerMappingPath();
    if (path.empty())
        return;
    FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr)
        return;
    std::fprintf(file, "schema=1\n");
    for (int i = 0; i < CONTROLLER_BUTTON_COUNT; ++i)
        std::fprintf(file, "%d=%d\n", i, static_cast<int>(g_controller_bindings[i]));
    std::fclose(file);
}

void LoadControllerBindings()
{
    SetDefaultControllerBindings();
    const std::string path = GetControllerMappingPath();
    FILE* file = path.empty() ? nullptr : std::fopen(path.c_str(), "rb");
    if (file == nullptr)
        return;
    char line[64];
    while (std::fgets(line, sizeof(line), file) != nullptr)
    {
        int button = -1;
        int action = -1;
        if (std::sscanf(line, "%d=%d", &button, &action) == 2 &&
            button >= 0 && button < CONTROLLER_BUTTON_COUNT &&
            action >= 0 && action < static_cast<int>(RoR::AndroidControllerAction::COUNT))
        {
            g_controller_bindings[button] =
                static_cast<RoR::AndroidControllerAction>(action);
        }
    }
    std::fclose(file);
}

void ClearPaddleboatControls()
{
    g_vehicle_controls.analog_accelerate = 0.0f;
    g_vehicle_controls.analog_brake = 0.0f;
    g_vehicle_controls.analog_steer = 0.0f;
    g_vehicle_controls.camera_x = 0.0f;
    g_vehicle_controls.camera_y = 0.0f;
    g_vehicle_controls.controller_starter = false;
    g_vehicle_controls.horn = 0.0f;
    g_previous_controller_buttons = 0;
    g_gamepad_ui_state = RoR::AndroidGamepadUiState();
    RecomputeVehicleControls();
}

void LogController(int32_t controller_index, const char* status)
{
    char name[PADDLEBOAT_STRING_TABLE_ENTRY_MAX_SIZE] = {};
    Paddleboat_Controller_Info info = {};
    Paddleboat_getControllerName(controller_index, sizeof(name), name);
    const Paddleboat_ErrorCode info_result =
        Paddleboat_getControllerInfo(controller_index, &info);
    if (info_result == PADDLEBOAT_NO_ERROR)
    {
        __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                "controller %s: index=%d name='%s' vendor=0x%04x product=0x%04x flags=0x%08x",
                status, controller_index, name, info.vendorId, info.productId,
                info.controllerFlags);
    }
    else
    {
        __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                "controller %s: index=%d", status, controller_index);
    }
}

void HandleControllerStatus(int32_t controller_index,
        Paddleboat_ControllerStatus status, void*)
{
    if (status == PADDLEBOAT_CONTROLLER_JUST_CONNECTED)
    {
        LogController(controller_index, "connected");
        if (g_active_controller_index < 0)
        {
            g_active_controller_index = controller_index;
            g_previous_controller_buttons = 0;
            __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                    "controller selected: index=%d", controller_index);
        }
    }
    else if (status == PADDLEBOAT_CONTROLLER_JUST_DISCONNECTED)
    {
        LogController(controller_index, "disconnected");
        if (g_active_controller_index == controller_index)
        {
            g_active_controller_index = -1;
            ClearPaddleboatControls();
        }
    }
}

bool* GetControllerPulse(RoR::AndroidControllerAction action)
{
    switch (action)
    {
    case RoR::AndroidControllerAction::IGNITION: return &g_vehicle_controls.toggle_contact_pulse;
    case RoR::AndroidControllerAction::PARKING_BRAKE: return &g_vehicle_controls.parking_brake_pulse;
    case RoR::AndroidControllerAction::VEHICLE_HUD: return &g_vehicle_controls.toggle_hud_stats_pulse;
    case RoR::AndroidControllerAction::CAMERA_CYCLE: return &g_vehicle_controls.camera_change_pulse;
    case RoR::AndroidControllerAction::CAMERA_RESET: return &g_vehicle_controls.camera_reset_pulse;
    case RoR::AndroidControllerAction::BLINK_LEFT: return &g_vehicle_controls.blink_left_pulse;
    case RoR::AndroidControllerAction::BLINK_RIGHT: return &g_vehicle_controls.blink_right_pulse;
    case RoR::AndroidControllerAction::SURVEY_MAP: return &g_vehicle_controls.survey_map_pulse;
    case RoR::AndroidControllerAction::PAUSE_MENU: return &g_vehicle_controls.pause_menu_pulse;
    case RoR::AndroidControllerAction::SHIFT_DOWN: return &g_vehicle_controls.shift_down_pulse;
    case RoR::AndroidControllerAction::SHIFT_UP: return &g_vehicle_controls.shift_up_pulse;
    case RoR::AndroidControllerAction::LOOKBACK: return &g_vehicle_controls.camera_lookback_pulse;
    default: return nullptr;
    }
}

void QueueControllerButtonPulses(uint32_t pressed)
{
    for (int button = 0; button < CONTROLLER_BUTTON_COUNT; ++button)
    {
        if ((pressed & (uint32_t(1) << button)) != 0)
        {
            bool* pulse = GetControllerPulse(g_controller_bindings[button]);
            if (pulse != nullptr)
            {
                *pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                        "queued %s pulse from %s (Paddleboat)",
                        CONTROLLER_ACTION_NAMES[static_cast<int>(g_controller_bindings[button])],
                        CONTROLLER_BUTTON_NAMES[button]);
            }
        }
    }
}

void EnablePaddleboatAxes()
{
    const uint64_t active_axes = Paddleboat_getActiveAxisMask();
    const uint64_t new_axes = active_axes & ~g_enabled_controller_axes;
    // Android motion-axis IDs occupy the 0..63 range represented by the
    // Paddleboat uint64_t mask. The NDK headers do not expose Java's MAX_AXIS.
    for (int32_t axis = 0; axis < 64; ++axis)
    {
        if ((new_axes & (uint64_t(1) << axis)) != 0)
            GameActivityPointerAxes_enableAxis(axis);
    }
    g_enabled_controller_axes |= active_axes;
}

void PollPaddleboatController()
{
    if (!g_paddleboat_initialized)
        return;

    if (g_active_controller_index < 0 ||
        Paddleboat_getControllerStatus(g_active_controller_index) != PADDLEBOAT_CONTROLLER_ACTIVE)
    {
        g_active_controller_index = -1;
        for (int32_t i = 0; i < PADDLEBOAT_MAX_CONTROLLERS; ++i)
        {
            if (Paddleboat_getControllerStatus(i) == PADDLEBOAT_CONTROLLER_ACTIVE)
            {
                g_active_controller_index = i;
                g_previous_controller_buttons = 0;
                LogController(i, "selected");
                break;
            }
        }
    }

    if (g_active_controller_index < 0)
    {
        ClearPaddleboatControls();
        return;
    }

    Paddleboat_Controller_Data data = {};
    if (Paddleboat_getControllerData(g_active_controller_index, &data) != PADDLEBOAT_NO_ERROR)
    {
        ClearPaddleboatControls();
        return;
    }

    const uint32_t pressed = data.buttonsDown & ~g_previous_controller_buttons;
    QueueControllerButtonPulses(pressed);
    g_previous_controller_buttons = data.buttonsDown;

    g_vehicle_controls.analog_steer = ApplyStickDeadzone(data.leftStick.stickX);
    float digital_accelerate = 0.0f;
    float digital_brake = 0.0f;
    g_vehicle_controls.controller_starter = false;
    g_vehicle_controls.horn = 0.0f;
    for (int button = 0; button < CONTROLLER_BUTTON_COUNT; ++button)
    {
        if ((data.buttonsDown & (uint32_t(1) << button)) == 0)
            continue;
        switch (g_controller_bindings[button])
        {
        case RoR::AndroidControllerAction::ACCELERATE: digital_accelerate = 1.0f; break;
        case RoR::AndroidControllerAction::BRAKE: digital_brake = 1.0f; break;
        case RoR::AndroidControllerAction::STARTER: g_vehicle_controls.controller_starter = true; break;
        case RoR::AndroidControllerAction::HORN: g_vehicle_controls.horn = 1.0f; break;
        default: break;
        }
    }
    g_vehicle_controls.analog_accelerate = ClampUnit(std::max(data.triggerR2, digital_accelerate));
    g_vehicle_controls.analog_brake = ClampUnit(std::max(data.triggerL2, digital_brake));
    g_vehicle_controls.camera_x = ApplyStickDeadzone(data.rightStick.stickX);
    g_vehicle_controls.camera_y = ApplyStickDeadzone(data.rightStick.stickY);
    g_gamepad_ui_state.connected = true;
    g_gamepad_ui_state.activate =
        (data.buttonsDown & PADDLEBOAT_BUTTON_A) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.cancel =
        (data.buttonsDown & PADDLEBOAT_BUTTON_B) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.input =
        (data.buttonsDown & PADDLEBOAT_BUTTON_X) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.menu =
        (data.buttonsDown & PADDLEBOAT_BUTTON_Y) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.dpad_left =
        (data.buttonsDown & PADDLEBOAT_BUTTON_DPAD_LEFT) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.dpad_right =
        (data.buttonsDown & PADDLEBOAT_BUTTON_DPAD_RIGHT) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.dpad_up =
        (data.buttonsDown & PADDLEBOAT_BUTTON_DPAD_UP) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.dpad_down =
        (data.buttonsDown & PADDLEBOAT_BUTTON_DPAD_DOWN) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.stick_left = ClampUnit(-data.leftStick.stickX);
    g_gamepad_ui_state.stick_right = ClampUnit(data.leftStick.stickX);
    g_gamepad_ui_state.stick_up = ClampUnit(-data.leftStick.stickY);
    g_gamepad_ui_state.stick_down = ClampUnit(data.leftStick.stickY);
    g_gamepad_ui_state.focus_previous =
        (data.buttonsDown & PADDLEBOAT_BUTTON_L1) != 0 ? 1.0f : 0.0f;
    g_gamepad_ui_state.focus_next =
        (data.buttonsDown & PADDLEBOAT_BUTTON_R1) != 0 ? 1.0f : 0.0f;
    RecomputeVehicleControls();
}

void UpdatePaddleboat()
{
    std::lock_guard<std::mutex> lock(g_paddleboat_mutex);
    if (!g_paddleboat_initialized)
        return;
    bool attached = false;
    JNIEnv* env = nullptr;
    JavaVM* vm = g_app->activity->vm;
    const jint get_env_result = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (get_env_result == JNI_EDETACHED)
    {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
            env = nullptr;
        else
            attached = true;
    }
    else if (get_env_result != JNI_OK)
    {
        env = nullptr;
    }
    if (env != nullptr)
    {
        Paddleboat_update(env);
        EnablePaddleboatAxes();
    }
    if (attached)
        vm->DetachCurrentThread();
}

void InitializePaddleboat()
{
    // Paddleboat_onStart() registers an Android InputDeviceListener and must
    // run on an Activity thread with a Looper. TrusslineActivity owns the SDK
    // lifecycle; the native GameActivity thread only loads persisted bindings.
    LoadControllerBindings();
}
#endif

void FinishActivity()
{
    if (g_app == nullptr || g_app->activity == nullptr ||
        g_app->activity->javaGameActivity == nullptr)
        return;
    bool attached = false;
    JNIEnv* env = nullptr;
    JavaVM* vm = g_app->activity->vm;
    const jint get_env_result = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (get_env_result == JNI_EDETACHED)
    {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
            env = nullptr;
        else
            attached = true;
    }
    else if (get_env_result != JNI_OK)
    {
        env = nullptr;
    }
    if (env != nullptr)
    {
        jobject activity = g_app->activity->javaGameActivity;
        jclass activity_class = env->GetObjectClass(activity);
        jmethodID finish_method = activity_class == nullptr ? nullptr :
            env->GetMethodID(activity_class, "finishFromNative", "()V");
        if (finish_method != nullptr)
            env->CallVoidMethod(activity, finish_method);
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
            __android_log_print(ANDROID_LOG_ERROR, "Trussline",
                    "could not finish GameActivity after native shutdown");
        }
        if (activity_class != nullptr)
            env->DeleteLocalRef(activity_class);
    }
    if (attached)
        vm->DetachCurrentThread();
}

void ProcessGameActivityInput()
{
    // Preserve edges for the remainder of this render iteration. A fast tap
    // can contain DOWN and UP in one swapped GameActivity buffer; the level
    // state alone would otherwise be false before Dear ImGui ever sees it.
    g_touch_pressed_this_pump = false;
    g_touch_released_this_pump = false;
#ifdef ROR_HAVE_PADDLEBOAT
    UpdatePaddleboat();
#endif
    android_input_buffer* input_buffer = android_app_swap_input_buffers(g_app);
    if (input_buffer == nullptr)
    {
#ifdef ROR_HAVE_PADDLEBOAT
        PollPaddleboatController();
#endif
        return;
    }

    for (uint64_t i = 0; i < input_buffer->keyEventsCount; ++i)
    {
        const GameActivityKeyEvent& event = input_buffer->keyEvents[i];
#ifdef ROR_HAVE_PADDLEBOAT
        if (g_paddleboat_initialized &&
            Paddleboat_processGameActivityKeyInputEvent(&event, sizeof(event)) != 0)
        {
            continue;
        }
#endif
        bool first_press = false;
        if (event.action == AKEY_EVENT_ACTION_DOWN)
        {
            first_press = g_vehicle_controls.pressed_keys.insert(event.keyCode).second;
        }
        else if (event.action == AKEY_EVENT_ACTION_UP)
        {
            g_vehicle_controls.pressed_keys.erase(event.keyCode);
        }

        if (!IsVehicleControlKey(event.keyCode))
            continue;

        if (event.action == AKEY_EVENT_ACTION_DOWN)
        {
            if (first_press && (event.keyCode == AKEYCODE_BUTTON_X || event.keyCode == AKEYCODE_X))
            {
                g_vehicle_controls.toggle_contact_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued ignition-toggle pulse");
            }
            if (first_press && (event.keyCode == AKEYCODE_BUTTON_B || event.keyCode == AKEYCODE_P))
            {
                g_vehicle_controls.parking_brake_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued parking-brake pulse");
            }
            if (first_press && (event.keyCode == AKEYCODE_BUTTON_Y || event.keyCode == AKEYCODE_T))
            {
                g_vehicle_controls.toggle_hud_stats_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued vehicle-stats HUD pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_F)
            {
                g_vehicle_controls.toggle_perf_stats_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued performance-stats HUD pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_DPAD_UP)
            {
                g_vehicle_controls.camera_change_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued camera-style pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_DPAD_DOWN)
            {
                g_vehicle_controls.camera_reset_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued camera-reset pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_DPAD_LEFT)
            {
                g_vehicle_controls.blink_left_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued left-indicator pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_DPAD_RIGHT)
            {
                g_vehicle_controls.blink_right_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued right-indicator pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_BUTTON_SELECT)
            {
                g_vehicle_controls.survey_map_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued survey-map cycle pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_BUTTON_START)
            {
                g_vehicle_controls.pause_menu_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued pause-menu pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_BUTTON_L1)
            {
                g_vehicle_controls.shift_down_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued shift-down pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_BUTTON_R1)
            {
                g_vehicle_controls.shift_up_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued shift-up pulse");
            }
            if (first_press && event.keyCode == AKEYCODE_BUTTON_THUMBR)
            {
                g_vehicle_controls.camera_lookback_pulse = true;
                __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "queued camera-lookback pulse");
            }
        }
        RecomputeVehicleControls();
    }

    for (uint64_t i = 0; i < input_buffer->motionEventsCount; ++i)
    {
        const GameActivityMotionEvent& event = input_buffer->motionEvents[i];
#ifdef ROR_HAVE_PADDLEBOAT
        if (g_paddleboat_initialized &&
            Paddleboat_processGameActivityMotionInputEvent(&event, sizeof(event)) != 0)
        {
            continue;
        }
#endif
        if ((event.source & AINPUT_SOURCE_TOUCHSCREEN) == AINPUT_SOURCE_TOUCHSCREEN)
        {
            ProcessTouchEvent(event);
            continue;
        }
        const int32_t action = event.action & AMOTION_EVENT_ACTION_MASK;
        if ((event.source & AINPUT_SOURCE_JOYSTICK) != AINPUT_SOURCE_JOYSTICK ||
            action != AMOTION_EVENT_ACTION_MOVE || event.pointerCount == 0)
        {
            continue;
        }

        const GameActivityPointerAxes& axes = event.pointers[0];
        g_vehicle_controls.analog_steer = ApplyStickDeadzone(
                GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_X));
        g_vehicle_controls.analog_accelerate = ClampUnit(std::max(
                GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_GAS),
                GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_RTRIGGER)));
        g_vehicle_controls.analog_brake = ClampUnit(std::max(
                GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_BRAKE),
                GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_LTRIGGER)));
        const float camera_z = GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_Z);
        const float camera_rx = GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_RX);
        const float camera_rz = GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_RZ);
        const float camera_ry = GameActivityPointerAxes_getAxisValue(&axes, AMOTION_EVENT_AXIS_RY);
        g_vehicle_controls.camera_x = ApplyStickDeadzone(
                std::fabs(camera_rx) > std::fabs(camera_z) ? camera_rx : camera_z);
        g_vehicle_controls.camera_y = ApplyStickDeadzone(
                std::fabs(camera_ry) > std::fabs(camera_rz) ? camera_ry : camera_rz);
        RecomputeVehicleControls();
    }

#ifdef ROR_HAVE_PADDLEBOAT
    EnablePaddleboatAxes();
    PollPaddleboatController();
#endif

    android_app_clear_motion_events(input_buffer);
    android_app_clear_key_events(input_buffer);
}
#endif

#ifdef ROR_HAVE_GAME_ACTIVITY
void HandleAppCmd(android_app* app, int32_t cmd)
{
    switch (cmd)
    {
    case APP_CMD_INIT_WINDOW:
        // The ANativeWindow only exists between INIT_WINDOW and TERM_WINDOW.
        // OGRE's Vulkan RenderSystem builds its surface from it
        // (VkAndroidSurfaceCreateInfoKHR over ANativeWindow*), so nothing
        // graphical may happen before this point.
        g_native_window = app->window;
        g_window_ready = (app->window != nullptr);
        if (g_window_ready && g_window_was_lost)
        {
            g_window_restored = true;
            g_window_was_lost = false;
        }
        __android_log_print(ANDROID_LOG_INFO, "Trussline",
                            "APP_CMD_INIT_WINDOW (window=%p)", (void*)app->window);
        if (g_render_window != nullptr && app->window != nullptr)
        {
            g_render_window->_notifySurfaceCreated(app->window, nullptr);
        }
        break;

    case APP_CMD_TERM_WINDOW:
        // Release before clearing the ANativeWindow. The callback waits for
        // outstanding GPU work and destroys the VkSwapchainKHR/VkSurfaceKHR
        // that were created from this window.
        if (g_render_window != nullptr)
        {
            g_render_window->_notifySurfaceDestroyed();
        }
        g_native_window = nullptr;
        g_window_ready = false;
        g_window_was_lost = true;
        ResetVehicleControls();
        ResetTouchState();
        __android_log_print(ANDROID_LOG_INFO, "Trussline",
                            "APP_CMD_TERM_WINDOW - Vulkan surface released");
        break;

    case APP_CMD_LOST_FOCUS:
        ResetVehicleControls();
        ResetTouchState();
        break;

    case APP_CMD_STOP:
        ResetVehicleControls();
        break;

    default:
        break;
    }
}

/// Drain pending events. Called both while waiting for the window and, later,
/// from the render loop.
///
/// Note the timeout is evaluated *inside* the call rather than hoisted into a
/// variable. Spike A lost time to exactly that: caching the timeout meant the
/// looper never woke for new events and zero frames were drawn.
void PumpEvents(int timeout_ms)
{
    int events = 0;
    int ident = 0;
    android_poll_source* source = nullptr;
    while ((ident = ALooper_pollOnce(timeout_ms, nullptr, &events, (void**)&source)) >= 0)
    {
        if (source != nullptr)
        {
            source->process(g_app, source);
        }
        if (g_app->destroyRequested != 0)
        {
            return;
        }
        timeout_ms = 0; // drain the rest without blocking again
    }
    ProcessGameActivityInput();
}
#endif // ROR_HAVE_GAME_ACTIVITY

} // namespace

#ifdef ROR_HAVE_PADDLEBOAT
extern "C" JNIEXPORT void JNICALL
Java_org_trussline_game_TrusslineActivity_nativeControllerOnStart(
        JNIEnv* env, jobject activity)
{
    std::lock_guard<std::mutex> lock(g_paddleboat_mutex);
    if (!g_paddleboat_initialized)
    {
        const Paddleboat_ErrorCode result = Paddleboat_init(env, activity);
        g_paddleboat_initialized = result == PADDLEBOAT_NO_ERROR;
        if (g_paddleboat_initialized)
            Paddleboat_setControllerStatusCallback(HandleControllerStatus, nullptr);
        __android_log_print(g_paddleboat_initialized ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR,
                "Trussline/Input", "Paddleboat 2.0.2 UI-thread initialization result=%d",
                static_cast<int>(result));
    }
    if (g_paddleboat_initialized)
        Paddleboat_onStart(env);
}

extern "C" JNIEXPORT void JNICALL
Java_org_trussline_game_TrusslineActivity_nativeControllerOnStop(
        JNIEnv* env, jobject)
{
    std::lock_guard<std::mutex> lock(g_paddleboat_mutex);
    if (g_paddleboat_initialized)
        Paddleboat_onStop(env);
}
#endif // ROR_HAVE_PADDLEBOAT

namespace {

// Mod install result, handed over from the Java worker thread that performed
// the copy. Guarded rather than atomic because it carries two strings.
std::mutex             g_mod_install_mutex;
RoR::AndroidModInstallState g_mod_install_state = RoR::AndroidModInstallState::NONE;
std::string            g_mod_install_path;
std::string            g_mod_install_message;

} // namespace

extern "C" JNIEXPORT void JNICALL
Java_org_trussline_game_TrusslineActivity_nativeModInstallFinished(
        JNIEnv* env, jobject, jboolean ok, jstring installed_path, jstring message)
{
    auto to_std = [env](jstring value) -> std::string {
        if (value == nullptr)
            return std::string();
        const char* chars = env->GetStringUTFChars(value, nullptr);
        std::string result = chars != nullptr ? std::string(chars) : std::string();
        if (chars != nullptr)
            env->ReleaseStringUTFChars(value, chars);
        return result;
    };

    const std::string path = to_std(installed_path);
    const std::string text = to_std(message);

    std::lock_guard<std::mutex> lock(g_mod_install_mutex);
    if (ok == JNI_TRUE)
    {
        g_mod_install_state = RoR::AndroidModInstallState::INSTALLED;
    }
    else
    {
        // Java sends a null message for "the user dismissed the picker", which
        // is an ordinary outcome and must not surface as an error.
        g_mod_install_state = text.empty()
            ? RoR::AndroidModInstallState::CANCELLED
            : RoR::AndroidModInstallState::FAILED;
    }
    g_mod_install_path = path;
    g_mod_install_message = text;

    __android_log_print(ANDROID_LOG_INFO, "Trussline/ModInstall",
            "install finished: ok=%d path='%s' message='%s'",
            static_cast<int>(ok == JNI_TRUE), path.c_str(), text.c_str());
}

bool RoR::AndroidRequestModInstall()
{
    if (g_app == nullptr || g_app->activity == nullptr ||
        g_app->activity->javaGameActivity == nullptr)
        return false;

    bool attached = false;
    JNIEnv* env = nullptr;
    JavaVM* vm = g_app->activity->vm;
    const jint get_env_result = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (get_env_result == JNI_EDETACHED)
    {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
            return false;
        attached = true;
    }
    else if (get_env_result != JNI_OK)
    {
        return false;
    }

    bool ok = false;
    jobject activity = g_app->activity->javaGameActivity;
    jclass activity_class = env->GetObjectClass(activity);
    jmethodID method = activity_class == nullptr ? nullptr :
        env->GetMethodID(activity_class, "trusslineRequestModInstall", "()V");
    if (method != nullptr)
    {
        env->CallVoidMethod(activity, method);
        ok = true;
    }
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_ERROR, "Trussline/ModInstall",
                "trusslineRequestModInstall threw; mod installation is unavailable this run");
        ok = false;
    }
    if (activity_class != nullptr)
        env->DeleteLocalRef(activity_class);
    if (attached)
        vm->DetachCurrentThread();
    return ok;
}

RoR::AndroidModInstallState RoR::AndroidPollModInstall(std::string& out_path,
                                                       std::string& out_message)
{
    std::lock_guard<std::mutex> lock(g_mod_install_mutex);
    const RoR::AndroidModInstallState state = g_mod_install_state;
    if (state == RoR::AndroidModInstallState::NONE)
        return state;

    out_path = g_mod_install_path;
    out_message = g_mod_install_message;
    g_mod_install_state = RoR::AndroidModInstallState::NONE;
    g_mod_install_path.clear();
    g_mod_install_message.clear();
    return state;
}

namespace RoR {

void AndroidTraceBegin(const char* name)
{
    ATrace_beginSection(name);
}

void AndroidTraceEnd()
{
    ATrace_endSection();
}

void AndroidRedirectStdioToLogcat()
{
    static bool s_started = false;
    if (s_started)
        return;

    static int  s_pipe[2];
    if (pipe(s_pipe) != 0)
        return;

    // Line-buffer stdout so messages reach logcat promptly rather than only
    // when a 4 KB buffer happens to fill.
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    dup2(s_pipe[1], STDOUT_FILENO);
    dup2(s_pipe[1], STDERR_FILENO);

    std::thread([]() {
        char line[512];
        ssize_t n;
        while ((n = read(s_pipe[0], line, sizeof(line) - 1)) > 0)
        {
            if (line[n - 1] == '\n')
                --n;
            line[n] = '\0';
            __android_log_write(ANDROID_LOG_INFO, "Trussline/stdio", line);
        }
    }).detach();

    s_started = true;
}

ANativeWindow* AndroidGetNativeWindow()
{
    // Tracked separately from android_app so this stays available even in a
    // build without GameActivity - AppContext needs it to create the render
    // window, and gating it on the entry point would be a link error in a
    // configuration that is otherwise perfectly buildable.
    return g_native_window;
}

android_app* AndroidGetApp()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    return g_app;
#else
    return nullptr;
#endif
}

void AndroidPumpEvents(int timeout_ms)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    if (g_app != nullptr)
    {
        PumpEvents(timeout_ms);
    }
#else
    (void)timeout_ms;
#endif
}

void AndroidConsumeInputState(AndroidInputState& out_state)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    out_state.accelerate = g_vehicle_controls.accelerate;
    out_state.brake = g_vehicle_controls.brake;
    out_state.steer_left = g_vehicle_controls.steer_left;
    out_state.steer_right = g_vehicle_controls.steer_right;
    out_state.starter = g_vehicle_controls.starter;
    out_state.horn = std::max(g_vehicle_controls.horn,
            g_vehicle_controls.pressed_keys.count(AKEYCODE_BUTTON_THUMBL) ? 1.0f : 0.0f);
    out_state.camera_rotate_left = ClampUnit(-g_vehicle_controls.camera_x);
    out_state.camera_rotate_right = ClampUnit(g_vehicle_controls.camera_x);
    out_state.camera_rotate_up = ClampUnit(-g_vehicle_controls.camera_y);
    out_state.camera_rotate_down = ClampUnit(g_vehicle_controls.camera_y);
    out_state.toggle_contact = g_vehicle_controls.toggle_contact_pulse ? 1.0f : 0.0f;
    out_state.parking_brake = g_vehicle_controls.parking_brake_pulse ? 1.0f : 0.0f;
    out_state.toggle_hud_stats = g_vehicle_controls.toggle_hud_stats_pulse ? 1.0f : 0.0f;
    out_state.toggle_perf_stats = g_vehicle_controls.toggle_perf_stats_pulse ? 1.0f : 0.0f;
    out_state.camera_change = g_vehicle_controls.camera_change_pulse ? 1.0f : 0.0f;
    out_state.camera_reset = g_vehicle_controls.camera_reset_pulse ? 1.0f : 0.0f;
    out_state.camera_lookback = g_vehicle_controls.camera_lookback_pulse ? 1.0f : 0.0f;
    out_state.survey_map = g_vehicle_controls.survey_map_pulse ? 1.0f : 0.0f;
    out_state.pause_menu = g_vehicle_controls.pause_menu_pulse ? 1.0f : 0.0f;
    out_state.blink_left = g_vehicle_controls.blink_left_pulse ? 1.0f : 0.0f;
    out_state.blink_right = g_vehicle_controls.blink_right_pulse ? 1.0f : 0.0f;
    out_state.shift_down = g_vehicle_controls.shift_down_pulse ? 1.0f : 0.0f;
    out_state.shift_up = g_vehicle_controls.shift_up_pulse ? 1.0f : 0.0f;
    g_vehicle_controls.toggle_contact_pulse = false;
    g_vehicle_controls.parking_brake_pulse = false;
    g_vehicle_controls.toggle_hud_stats_pulse = false;
    g_vehicle_controls.toggle_perf_stats_pulse = false;
    g_vehicle_controls.camera_change_pulse = false;
    g_vehicle_controls.camera_reset_pulse = false;
    g_vehicle_controls.camera_lookback_pulse = false;
    g_vehicle_controls.survey_map_pulse = false;
    g_vehicle_controls.pause_menu_pulse = false;
    g_vehicle_controls.blink_left_pulse = false;
    g_vehicle_controls.blink_right_pulse = false;
    g_vehicle_controls.shift_down_pulse = false;
    g_vehicle_controls.shift_up_pulse = false;
#else
    out_state = AndroidInputState();
#endif
}

void AndroidGetTouchState(AndroidTouchState& out_state)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    out_state = AndroidTouchState();
    out_state.primary_id = g_primary_touch_id;
    out_state.primary_x = g_last_touch_x;
    out_state.primary_y = g_last_touch_y;
    out_state.primary_down = g_primary_touch_id >= 0;
    out_state.primary_pressed = g_touch_pressed_this_pump;
    out_state.primary_released = g_touch_released_this_pump;
    out_state.has_position = g_has_touch_position;
    for (const auto& entry : g_touch_points)
    {
        if (out_state.count >= AndroidTouchState::MAX_TOUCH_POINTS)
            break;
        out_state.points[out_state.count++] = entry.second;
    }
#else
    out_state = AndroidTouchState();
#endif
}

void AndroidSetTouchInputEvents(const AndroidMappedInputEvent* events, int count)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    std::vector<int32_t> previous_ids;
    previous_ids.reserve(g_touch_input_events.size());
    for (size_t i = 0; i < g_touch_input_events.size(); ++i)
        previous_ids.push_back(g_touch_input_events[i].event_id);
    g_touch_input_events.clear();
    if (events != nullptr && count > 0)
    {
        g_touch_input_events.reserve(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            if (events[i].event_id >= 0 && events[i].value > 0.0f)
                g_touch_input_events.push_back(events[i]);
        }
    }
    std::vector<int32_t> current_ids;
    current_ids.reserve(g_touch_input_events.size());
    for (size_t i = 0; i < g_touch_input_events.size(); ++i)
        current_ids.push_back(g_touch_input_events[i].event_id);
    if (current_ids != previous_ids)
    {
        char summary[256];
        int offset = std::snprintf(summary, sizeof(summary), "touch actions:");
        for (size_t i = 0; i < g_touch_input_events.size() && i < 8 && offset > 0 &&
             offset < static_cast<int>(sizeof(summary)); ++i)
        {
            offset += std::snprintf(summary + offset, sizeof(summary) - offset,
                    " %d=%.2f", g_touch_input_events[i].event_id,
                    g_touch_input_events[i].value);
        }
        __android_log_write(ANDROID_LOG_INFO, "Trussline/Input", summary);
    }
#else
    (void)events;
    (void)count;
#endif
}

int AndroidGetTouchInputEvents(AndroidMappedInputEvent* out_events, int capacity)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    if (out_events == nullptr || capacity <= 0)
        return 0;
    const int count = std::min(capacity, static_cast<int>(g_touch_input_events.size()));
    std::copy(g_touch_input_events.begin(), g_touch_input_events.begin() + count, out_events);
    return count;
#else
    (void)out_events;
    (void)capacity;
    return 0;
#endif
}

void AndroidSetTouchOverlayCapturing(bool capturing)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    g_touch_overlay_capturing = capturing;
#else
    (void)capturing;
#endif
}

bool AndroidIsTouchOverlayCapturing()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    return g_touch_overlay_capturing;
#else
    return false;
#endif
}

namespace {

#ifdef ROR_HAVE_GAME_ACTIVITY
void CopyGameTextInputState(void* context, const GameTextInputState* state)
{
    AndroidTextInputState* out = static_cast<AndroidTextInputState*>(context);
    if (state == nullptr || state->text_UTF8 == nullptr)
    {
        *out = AndroidTextInputState();
        return;
    }
    out->text.assign(state->text_UTF8, static_cast<size_t>(state->text_length));
    out->selection_start = state->selection.start;
    out->selection_end = state->selection.end;
}
#endif

} // namespace

void AndroidSetTextInputActive(bool active, const AndroidTextInputState& initial_state)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    if (g_app == nullptr || g_app->activity == nullptr)
        return;

    if (!active)
    {
        if (g_text_input_active)
        {
            GameActivity_hideSoftInput(g_app->activity, 0);
            __android_log_print(ANDROID_LOG_INFO, "Trussline/Input", "Game Text Input hidden");
        }
        g_text_input_active = false;
        return;
    }

    GameTextInputState state = {};
    state.text_UTF8 = initial_state.text.c_str();
    state.text_length = static_cast<int32_t>(initial_state.text.size());
    state.selection.start = initial_state.selection_start;
    state.selection.end = initial_state.selection_end;
    state.composingRegion.start = SPAN_UNDEFINED;
    state.composingRegion.end = SPAN_UNDEFINED;
    GameActivity_setTextInputState(g_app->activity, &state);
    g_last_text_input_state = initial_state;
    if (!g_text_input_active)
    {
        GameActivity_showSoftInput(g_app->activity, GAMEACTIVITY_SHOW_SOFT_INPUT_IMPLICIT);
        __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
                "Game Text Input shown (initial_bytes=%zu)", initial_state.text.size());
    }
    else
    {
        GameActivity_restartInput(g_app->activity);
    }
    g_text_input_active = true;
#else
    (void)active;
    (void)initial_state;
#endif
}

bool AndroidConsumeTextInputState(AndroidTextInputState& out_state)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    if (!g_text_input_active || g_app == nullptr || g_app->activity == nullptr)
        return false;

    AndroidTextInputState current;
    GameActivity_getTextInputState(g_app->activity, CopyGameTextInputState, &current);
    if (current.text == g_last_text_input_state.text &&
        current.selection_start == g_last_text_input_state.selection_start &&
        current.selection_end == g_last_text_input_state.selection_end)
    {
        return false;
    }
    g_last_text_input_state = current;
    out_state = current;
    __android_log_print(ANDROID_LOG_INFO, "Trussline/Input",
            "Game Text Input update (bytes=%zu selection=%d..%d)",
            current.text.size(), current.selection_start, current.selection_end);
    return true;
#else
    (void)out_state;
    return false;
#endif
}

bool AndroidIsKeyDown(int32_t android_keycode)
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    return g_vehicle_controls.pressed_keys.count(android_keycode) != 0;
#else
    (void)android_keycode;
    return false;
#endif
}

void AndroidGetGamepadUiState(AndroidGamepadUiState& out_state)
{
#ifdef ROR_HAVE_PADDLEBOAT
    out_state = g_gamepad_ui_state;
#else
    out_state = AndroidGamepadUiState();
#endif
}

int AndroidGetControllerButtonCount()
{
    return CONTROLLER_BUTTON_COUNT;
}

const char* AndroidGetControllerButtonName(int button_index)
{
    return button_index >= 0 && button_index < CONTROLLER_BUTTON_COUNT
        ? CONTROLLER_BUTTON_NAMES[button_index] : "Unknown";
}

const char* AndroidGetControllerActionName(AndroidControllerAction action)
{
    const int index = static_cast<int>(action);
    return index >= 0 && index < static_cast<int>(AndroidControllerAction::COUNT)
        ? CONTROLLER_ACTION_NAMES[index] : "Unknown";
}

AndroidControllerAction AndroidGetControllerBinding(int button_index)
{
    return button_index >= 0 && button_index < CONTROLLER_BUTTON_COUNT
        ? g_controller_bindings[button_index] : AndroidControllerAction::NONE;
}

void AndroidSetControllerBinding(int button_index, AndroidControllerAction action)
{
    if (button_index < 0 || button_index >= CONTROLLER_BUTTON_COUNT ||
        action < AndroidControllerAction::NONE || action >= AndroidControllerAction::COUNT)
        return;
    g_controller_bindings[button_index] = action;
    SaveControllerBindings();
}

void AndroidResetControllerBindings()
{
    SetDefaultControllerBindings();
    SaveControllerBindings();
}

void AndroidSetRenderWindow(Ogre::RenderWindow* render_window)
{
    g_render_window = render_window;
}

bool AndroidWaitForWindow()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    while (!g_window_ready && g_app != nullptr && g_app->destroyRequested == 0)
    {
        PumpEvents(/*timeout_ms:*/-1);
    }
    return g_window_ready;
#else
    return g_native_window != nullptr;
#endif
}

bool AndroidGetWindowSize(int& out_width, int& out_height)
{
    if (g_native_window == nullptr)
        return false;

    out_width  = ANativeWindow_getWidth(g_native_window);
    out_height = ANativeWindow_getHeight(g_native_window);
    return out_width > 0 && out_height > 0;
}

namespace {
/// Native panel size, captured before any scaling so the scale is always
/// relative to the panel rather than to the last scaled buffer.
int   g_render_scale_base_w = 0;
int   g_render_scale_base_h = 0;
float g_render_scale = 1.f;

/// Ask the activity to set the surface's fixed buffer size. `0` restores
/// "size from layout", i.e. the native panel resolution.
bool AndroidRequestSurfaceSize(int width, int height)
{
    if (g_app == nullptr || g_app->activity == nullptr ||
        g_app->activity->javaGameActivity == nullptr)
        return false;

    bool attached = false;
    JNIEnv* env = nullptr;
    JavaVM* vm = g_app->activity->vm;
    const jint get_env_result = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (get_env_result == JNI_EDETACHED)
    {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK)
            return false;
        attached = true;
    }
    else if (get_env_result != JNI_OK)
    {
        return false;
    }

    bool ok = false;
    jobject activity = g_app->activity->javaGameActivity;
    jclass activity_class = env->GetObjectClass(activity);
    jmethodID method = activity_class == nullptr ? nullptr :
        env->GetMethodID(activity_class, "trusslineSetSurfaceSize", "(II)V");
    if (method != nullptr)
    {
        env->CallVoidMethod(activity, method, static_cast<jint>(width), static_cast<jint>(height));
        ok = true;
    }
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_ERROR, "Trussline",
                "trusslineSetSurfaceSize threw; dynamic resolution disabled for this run");
        ok = false;
    }
    if (activity_class != nullptr)
        env->DeleteLocalRef(activity_class);
    if (attached)
        vm->DetachCurrentThread();
    return ok;
}
} // namespace

float AndroidGetRenderScale()
{
    return g_render_scale;
}

bool AndroidSetRenderScale(float scale)
{
    if (g_native_window == nullptr)
        return false;

    scale = std::max(0.4f, std::min(1.f, scale));

    if (g_render_scale_base_w <= 0 || g_render_scale_base_h <= 0)
    {
        // First call: whatever the window reports now *is* the unscaled panel.
        g_render_scale_base_w = ANativeWindow_getWidth(g_native_window);
        g_render_scale_base_h = ANativeWindow_getHeight(g_native_window);
        if (g_render_scale_base_w <= 0 || g_render_scale_base_h <= 0)
            return false;
    }

    // Even dimensions: an odd buffer width against a scaling display composer
    // is a chroma-siting problem on some panels, and costs nothing to avoid.
    const int w = std::max(2, (static_cast<int>(g_render_scale_base_w * scale) / 2) * 2);
    const int h = std::max(2, (static_cast<int>(g_render_scale_base_h * scale) / 2) * 2);

    if (w == ANativeWindow_getWidth(g_native_window) &&
        h == ANativeWindow_getHeight(g_native_window))
    {
        g_render_scale = scale;
        return false; // Already there; do not churn the swapchain.
    }

    // NOT `ANativeWindow_setBuffersGeometry`. That is the obvious NDK call and
    // it does nothing useful here: on Android Vulkan the swapchain extent comes
    // from the surface's `currentExtent`, which the driver derives from the
    // window's *default buffer size*, and only `SurfaceHolder.setFixedSize` on
    // the Java side moves that. Tried the NDK route first - the controller
    // stepped down through all four scales and the frame rate did not move by a
    // tenth of a frame, because nothing downstream ever saw a different size.
    if (!AndroidRequestSurfaceSize(scale >= 0.999f ? 0 : w, scale >= 0.999f ? 0 : h))
        return false;

    g_render_scale = scale;
    __android_log_print(ANDROID_LOG_INFO, "Trussline",
            "render scale %.2f -> buffer %dx%d (panel %dx%d)",
            scale, w, h, g_render_scale_base_w, g_render_scale_base_h);
    return true;
}

bool AndroidShouldQuit()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    return g_app != nullptr && g_app->destroyRequested != 0;
#else
    return false;
#endif
}

namespace {

std::string GetSessionRestoreMarkerPath()
{
    const char* data_path = AndroidGetInternalDataPath();
    return data_path != nullptr ? std::string(data_path) + "/session-restore.pending" : std::string();
}

} // namespace

bool AndroidHasPendingSessionRestore()
{
    const std::string path = GetSessionRestoreMarkerPath();
    if (path.empty())
        return false;

    FILE* marker = std::fopen(path.c_str(), "rb");
    if (marker == nullptr)
        return false;
    std::fclose(marker);
    return true;
}

bool AndroidSetPendingSessionRestore(bool pending)
{
    const std::string path = GetSessionRestoreMarkerPath();
    if (path.empty())
        return false;

    if (!pending)
    {
        errno = 0;
        return std::remove(path.c_str()) == 0 || errno == ENOENT;
    }

    FILE* marker = std::fopen(path.c_str(), "wb");
    if (marker == nullptr)
        return false;
    const char contents[] = "restore autosave.sav\n";
    const bool written = std::fwrite(contents, 1, sizeof(contents) - 1, marker) == sizeof(contents) - 1;
    const bool closed = std::fclose(marker) == 0;
    return written && closed;
}

bool AndroidConsumeWindowRestored()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    const bool restored = g_window_restored;
    g_window_restored = false;
    return restored;
#else
    return false;
#endif
}

const char* AndroidGetInternalDataPath()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    if (g_app != nullptr && g_app->activity != nullptr)
    {
        return g_app->activity->internalDataPath;
    }
#endif
    return nullptr;
}

const char* AndroidGetExternalDataPath()
{
#ifdef ROR_HAVE_GAME_ACTIVITY
    if (g_app != nullptr && g_app->activity != nullptr)
    {
        return g_app->activity->externalDataPath;
    }
#endif
    return nullptr;
}

} // namespace RoR

#ifdef ROR_HAVE_GAME_ACTIVITY
extern "C" void android_main(android_app* app)
{
    g_app = app;
    app->onAppCmd = HandleAppCmd;

#ifdef ROR_HAVE_PADDLEBOAT
    InitializePaddleboat();
#endif

    // X/Y are enabled by GameActivity. Standard controller triggers are not.
    GameActivityPointerAxes_enableAxis(AMOTION_EVENT_AXIS_GAS);
    GameActivityPointerAxes_enableAxis(AMOTION_EVENT_AXIS_BRAKE);
    GameActivityPointerAxes_enableAxis(AMOTION_EVENT_AXIS_LTRIGGER);
    GameActivityPointerAxes_enableAxis(AMOTION_EVENT_AXIS_RTRIGGER);

    __android_log_print(ANDROID_LOG_INFO, "Trussline",
                        "android_main entered; waiting for surface");

    // Block until the surface exists. Starting OGRE before this means creating
    // a Vulkan swapchain against a null ANativeWindow.
    while (!g_window_ready && app->destroyRequested == 0)
    {
        PumpEvents(/*timeout_ms:*/-1); // -1 = wait indefinitely for the next event
    }

    if (app->destroyRequested != 0)
    {
        __android_log_print(ANDROID_LOG_INFO, "Trussline",
                            "destroy requested before the surface appeared; exiting");
        _exit(0);
    }

    // Route stdout/stderr into logcat. RoR logs through OGRE's LogManager to a
    // file, but anything that reaches the standard streams - assertions, third
    // party libraries, early failures before the log exists - would otherwise
    // vanish silently on Android.
    RoR::AndroidRedirectStdioToLogcat();

    char  arg0[] = "RoR";
    char* argv[] = { arg0, nullptr };
    const int rc = main(1, argv);

    __android_log_print(ANDROID_LOG_INFO, "Trussline", "main() returned %d", rc);
    FinishActivity();

    // GameActivity sends pause/stop/destroy commands synchronously through
    // android_native_app_glue. Keep its worker alive long enough to acknowledge
    // those commands; returning here immediately leaves the UI thread blocked
    // in GameActivity.onPause() until Android reports an ANR.
    while (app->destroyRequested == 0)
        PumpEvents(/*timeout_ms:*/-1);

    // RoR owns process-lifetime singletons (including OGRE) and is not safely
    // re-entrant after main() returns. Do not leave a cached process that would
    // try to construct a second set when the launcher starts a new Activity.
    _exit(rc);
}
#endif // ROR_HAVE_GAME_ACTIVITY

#endif // __ANDROID__
