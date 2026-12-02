#pragma once

#include <windows.h>
#include <xinput.h>

enum class ControllerFamily { Unknown, Xbox, PS3, PS4, PS5, Count };
constexpr DWORD PromptLeftTrigger = 1u << 16;
constexpr DWORD PromptRightTrigger = 1u << 17;

struct ControllerPromptState {
    ControllerFamily family{};
    DWORD pressed{};
};

struct ControllerActivity {
    bool connected{};
    bool active_input{};
    bool just_connected{};
    bool just_disconnected{};
    ControllerFamily family{};
    DWORD connected_mask{};
};

struct ControllerSlotInfo {
    bool bound{};
    bool dynamic{};
    bool connected{};
    WORD vendor_id{};
    WORD product_id{};
    ControllerFamily family{};
};

struct ConnectedGamepadSnapshot {
    DWORD instance_id{};
    WORD buttons{};
    ControllerFamily family{};
};

// Serializes direct external SDL3 gamepad calls (e.g. co-op lobby) with controller_bridge.
// Note: backed by a non-recursive mutex — do NOT hold ControllerBridgeLock while calling
// any controller_bridge function (e.g. snapshot_connected_gamepads, release_snapshot_gamepads,
// poll_controller_activity, controller_state, etc.) or deadlock will occur.
class ControllerBridgeLock {
public:
    ControllerBridgeLock();
    ~ControllerBridgeLock();
    ControllerBridgeLock(const ControllerBridgeLock&) = delete;
    ControllerBridgeLock& operator=(const ControllerBridgeLock&) = delete;
};

bool initialize_controller_input();
bool bind_controller(DWORD slot, DWORD product);
bool bind_any_controller(DWORD slot);
bool enable_dynamic_controller_slot(DWORD slot);
ControllerFamily active_controller_family();
ControllerPromptState active_controller_prompt();
ControllerActivity poll_controller_activity();
ControllerSlotInfo controller_slot_info(DWORD slot);
unsigned snapshot_connected_gamepads(ConnectedGamepadSnapshot* out, unsigned max_count);
void release_snapshot_gamepads();
void observe_native_controller(DWORD slot, const XINPUT_STATE& state);
void observe_native_controller_disconnected(DWORD slot);
void controller_feedback_focus(bool focused);
void silence_controller_feedback();
void stop_controller_feedback();

// ERROR_NOT_FOUND means the slot belongs to the original Windows XInput path.
DWORD controller_state(DWORD slot, XINPUT_STATE* state);
DWORD controller_capabilities(DWORD slot, DWORD flags, XINPUT_CAPABILITIES* capabilities);
DWORD controller_vibration(DWORD slot, const XINPUT_VIBRATION* vibration);
