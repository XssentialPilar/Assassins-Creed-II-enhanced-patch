#include "controller_bridge.h"
#include "dualsense_feedback.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

namespace {

struct Slot {
    SDL_Gamepad* pad{};
    DWORD product{}, packet{};
    ULONGLONG last_scan{};
    WORD sdl_vendor{}, sdl_product{};
    XINPUT_GAMEPAD last{};
    XINPUT_VIBRATION vibration{};
    DWORD rumble_update{};
    ControllerFamily family{};
    DualSenseHaptics* haptics{};
    DualSenseTriggerForces trigger_forces{};
    DWORD trigger_retry{};
    DWORD impact_until{}, light_retry{};
    DWORD light_color{0xffffffff};
    bool bound{}, dynamic{}, matched_fallback{};
    bool sony_dualsense{};
    bool haptics_checked{}, using_haptics{};
};

struct AuxPad {
    SDL_Gamepad* pad{};
    SDL_JoystickID id{};
    ControllerFamily family{};
};

constexpr WORD VendorMicrosoft = 0x045e;
constexpr WORD VendorSony = 0x054c;
constexpr DWORD RumbleLeaseMs = 6000;
constexpr DWORD RumbleRefreshMs = 2000;
constexpr ULONGLONG HotplugScanMs = 250;

bool wireless_haptics_enabled = true;
bool initialized = false;
bool had_sdl_gamepad = false;

std::array<Slot, XUSER_MAX_COUNT> slots;
std::array<XINPUT_GAMEPAD, XUSER_MAX_COUNT> native_states;
std::array<bool, XUSER_MAX_COUNT> native_connected;
std::array<AuxPad, 8> aux_pads;
std::mutex state_lock;
DWORD active_slot = XUSER_MAX_COUNT;
DWORD active_native_slot = XUSER_MAX_COUNT;
ControllerFamily active_native_family = ControllerFamily::Unknown;
std::atomic<DWORD> prompt_state{};
std::atomic<bool> feedback_focused_hint{true};
bool feedback_focused = true;
bool pending_activity = false;
bool pending_connected = false;
bool pending_disconnected = false;

bool has_rumble(SDL_Gamepad* pad) {
    return SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
}

void update_triggers(Slot& slot, DWORD now) {
    if (!slot.sony_dualsense) return;
    const auto forces = dualsense_trigger_forces(slot.last, slot.vibration);
    if (forces == slot.trigger_forces || (slot.trigger_retry && now - slot.trigger_retry < 1000)) return;
    const auto report = dualsense_trigger_report(forces);
    if (SDL_SendGamepadEffect(slot.pad, report.data(), static_cast<int>(report.size()))) {
        slot.trigger_forces = forces;
        slot.trigger_retry = 0;
    } else {
        slot.trigger_retry = now;
    }
}

void update_light(Slot& slot, DWORD now, bool focused) {
    if (slot.family != ControllerFamily::PS4 && slot.family != ControllerFamily::PS5) return;
    const bool impact = slot.vibration.wLeftMotorSpeed >= 48000 || slot.vibration.wRightMotorSpeed >= 48000;
    if (impact) slot.impact_until = now + 400;
    constexpr DWORD Ivory = 0x847e73, Carmine = 0x9b182b;
    if (!impact && slot.impact_until && static_cast<LONG>(slot.impact_until - now) <= 0) slot.impact_until = 0;
    const DWORD color = focused ? (slot.impact_until ? Carmine : Ivory) : 0;
    if (color == slot.light_color || (slot.light_retry && now - slot.light_retry < 1000)) return;
    const auto properties = SDL_GetGamepadProperties(slot.pad);
    if (SDL_GetBooleanProperty(properties, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false) &&
        SDL_SetGamepadLED(slot.pad, static_cast<Uint8>(color >> 16), static_cast<Uint8>(color >> 8),
                          static_cast<Uint8>(color))) {
        slot.light_color = color;
        slot.light_retry = 0;
    } else {
        slot.light_retry = now;
    }
}

bool send_rumble(Slot& slot, const XINPUT_VIBRATION& vibration, DWORD now) {
    const bool active = vibration.wLeftMotorSpeed || vibration.wRightMotorSpeed;
    slot.rumble_update = now;
    if (active && slot.sony_dualsense && !slot.haptics_checked) {
        slot.haptics_checked = true;
        slot.haptics = open_dualsense_haptics(slot.pad, wireless_haptics_enabled);
    }
    const bool haptics = write_dualsense_haptics(slot.haptics, vibration);
    if (haptics && !slot.using_haptics) SDL_RumbleGamepad(slot.pad, 0, 0, 0);
    slot.using_haptics = haptics;
    const bool success = haptics || SDL_RumbleGamepad(slot.pad, vibration.wLeftMotorSpeed,
        vibration.wRightMotorSpeed, active ? RumbleLeaseMs : 0);
    if (success || !active) {
        slot.vibration = vibration;
    }
    update_triggers(slot, now);
    return success;
}

DWORD pack_prompt_state(ControllerFamily family, const XINPUT_GAMEPAD& gamepad) {
    DWORD state = static_cast<DWORD>(family) << 24;
    if (feedback_focused && family != ControllerFamily::Unknown) {
        state |= gamepad.wButtons;
        if (gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) state |= PromptLeftTrigger;
        if (gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) state |= PromptRightTrigger;
    }
    return state;
}

// Slot mutations are serialized by state_lock. Texture binds get a single atomic snapshot.
void publish_prompt_state_locked() {
    DWORD state = 0;
    if (active_slot < slots.size()) {
        const Slot& slot = slots[active_slot];
        state = pack_prompt_state(slot.family, slot.last);
    } else if (active_native_slot < native_states.size()) {
        state = pack_prompt_state(active_native_family, native_states[active_native_slot]);
    }
    prompt_state.store(state, std::memory_order_relaxed);
}

void select_prompt_slot_locked(DWORD index) {
    active_slot = index;
    active_native_slot = XUSER_MAX_COUNT;
    active_native_family = ControllerFamily::Unknown;
    publish_prompt_state_locked();
}

void select_native_prompt_slot_locked(DWORD index, ControllerFamily family) {
    active_slot = XUSER_MAX_COUNT;
    active_native_slot = index;
    active_native_family = family;
    publish_prompt_state_locked();
}

bool new_input(const XINPUT_GAMEPAD& before, const XINPUT_GAMEPAD& after) {
    const auto trigger = [](int previous, int current) {
        return current > XINPUT_GAMEPAD_TRIGGER_THRESHOLD &&
               (previous <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD || current - previous >= 16);
    };
    const auto stick = [](int previous, int current, int deadzone) {
        return std::abs(current) > deadzone &&
               (std::abs(previous) <= deadzone || std::abs(current - previous) >= 2048);
    };
    return (after.wButtons & ~before.wButtons) ||
        trigger(before.bLeftTrigger, after.bLeftTrigger) || trigger(before.bRightTrigger, after.bRightTrigger) ||
        stick(before.sThumbLX, after.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) ||
        stick(before.sThumbLY, after.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) ||
        stick(before.sThumbRX, after.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) ||
        stick(before.sThumbRY, after.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
}

ControllerFamily family_from_type(SDL_GamepadType type) {
    switch (type) {
        case SDL_GAMEPAD_TYPE_PS3: return ControllerFamily::PS3;
        case SDL_GAMEPAD_TYPE_PS4: return ControllerFamily::PS4;
        case SDL_GAMEPAD_TYPE_PS5: return ControllerFamily::PS5;
        case SDL_GAMEPAD_TYPE_XBOX360:
        case SDL_GAMEPAD_TYPE_XBOXONE: return ControllerFamily::Xbox;
        default: return ControllerFamily::Unknown;
    }
}

ControllerFamily family_from_sony_pid(Uint16 pid) {
    if (pid == 0x0ce6 || pid == 0x0df2) return ControllerFamily::PS5;
    if (pid == 0x0268) return ControllerFamily::PS3;
    return ControllerFamily::PS4;
}

ControllerFamily family_of(SDL_Gamepad* pad) {
    if (!pad) return ControllerFamily::Unknown;
    if (const auto family = family_from_type(SDL_GetRealGamepadType(pad)); family != ControllerFamily::Unknown) {
        return family;
    }
    if (const auto family = family_from_type(SDL_GetGamepadType(pad)); family != ControllerFamily::Unknown) {
        return family;
    }
    if (SDL_GetGamepadVendor(pad) == VendorSony) {
        return family_from_sony_pid(SDL_GetGamepadProduct(pad));
    }
    if (SDL_GetGamepadButtonLabel(pad, SDL_GAMEPAD_BUTTON_SOUTH) == SDL_GAMEPAD_BUTTON_LABEL_CROSS) {
        return ControllerFamily::PS4;
    }
    // Generic/standard/3rd-party SDL3 gamepads (GameSir/Ipega, 8BitDo, Logitech, PowerA, Switch Pro, etc.)
    // render Xbox-style prompts rather than failing classification.
    return ControllerFamily::Xbox;
}

ControllerFamily family_for_id(SDL_JoystickID id) {
    if (SDL_Gamepad* open_pad = SDL_GetGamepadFromID(id)) {
        return family_of(open_pad);
    }
    if (const auto family = family_from_type(SDL_GetRealGamepadTypeForID(id)); family != ControllerFamily::Unknown) {
        return family;
    }
    if (const auto family = family_from_type(SDL_GetGamepadTypeForID(id)); family != ControllerFamily::Unknown) {
        return family;
    }
    if (SDL_GetGamepadVendorForID(id) == VendorSony) {
        return family_from_sony_pid(SDL_GetGamepadProductForID(id));
    }
    return ControllerFamily::Xbox;
}

bool is_sony_dualsense(SDL_Gamepad* pad) {
    if (!pad || SDL_GetGamepadVendor(pad) != VendorSony) return false;
    if (SDL_GetRealGamepadType(pad) == SDL_GAMEPAD_TYPE_PS5) return true;
    const Uint16 pid = SDL_GetGamepadProduct(pad);
    return pid == 0x0ce6 || pid == 0x0df2;
}

void pump_sdl_gamepads_locked(bool flush_events) {
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) {
        return;
    }
    // SDL_UpdateGamepads() and SDL_FlushEvents() are safe from any thread; do not call
    // main-thread-only SDL_PumpEvents() from render/input threads (SDL_HINT_JOYSTICK_THREAD="1"
    // handles Windows device-change / RawInput delivery on SDL's dedicated thread).
    SDL_UpdateGamepads();
    if (flush_events && SDL_WasInit(SDL_INIT_EVENTS)) {
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    }
}

XINPUT_GAMEPAD read_buttons(SDL_Gamepad* pad) {
    static constexpr struct {
        SDL_GamepadButton sdl;
        WORD xbox;
    } buttons[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, XINPUT_GAMEPAD_A}, {SDL_GAMEPAD_BUTTON_EAST, XINPUT_GAMEPAD_B},
        {SDL_GAMEPAD_BUTTON_WEST, XINPUT_GAMEPAD_X}, {SDL_GAMEPAD_BUTTON_NORTH, XINPUT_GAMEPAD_Y},
        {SDL_GAMEPAD_BUTTON_BACK, XINPUT_GAMEPAD_BACK}, {SDL_GAMEPAD_BUTTON_START, XINPUT_GAMEPAD_START},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, XINPUT_GAMEPAD_LEFT_THUMB},
        {SDL_GAMEPAD_BUTTON_RIGHT_STICK, XINPUT_GAMEPAD_RIGHT_THUMB},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, XINPUT_GAMEPAD_LEFT_SHOULDER},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, XINPUT_GAMEPAD_DPAD_UP},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_DOWN},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_LEFT},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, XINPUT_GAMEPAD_DPAD_RIGHT},
    };
    XINPUT_GAMEPAD state{};
    for (const auto& button : buttons) {
        if (SDL_GetGamepadButton(pad, button.sdl)) {
            state.wButtons |= button.xbox;
        }
    }
    const auto axis = [pad](SDL_GamepadAxis id) { return SDL_GetGamepadAxis(pad, id); };
    const auto flip = [](Sint16 value) { return static_cast<SHORT>(value == -32768 ? 32767 : -value); };
    const auto trigger = [axis](SDL_GamepadAxis id) -> BYTE {
        const int clamped = std::clamp<int>(axis(id), 0, 32767);
        return static_cast<BYTE>(clamped * 255 / 32767);
    };
    state.sThumbLX = axis(SDL_GAMEPAD_AXIS_LEFTX);
    state.sThumbLY = flip(axis(SDL_GAMEPAD_AXIS_LEFTY));
    state.sThumbRX = axis(SDL_GAMEPAD_AXIS_RIGHTX);
    state.sThumbRY = flip(axis(SDL_GAMEPAD_AXIS_RIGHTY));
    state.bLeftTrigger = trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    state.bRightTrigger = trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    return state;
}

void release_aux_pad_id_locked(SDL_JoystickID id) {
    for (AuxPad& aux : aux_pads) {
        if (aux.pad && aux.id == id) {
            SDL_CloseGamepad(aux.pad);
            aux = {};
        }
    }
}

void release_all_aux_pads_locked() {
    for (AuxPad& aux : aux_pads) {
        if (aux.pad) {
            SDL_CloseGamepad(aux.pad);
            aux = {};
        }
    }
}

void reset_slot_pad_locked(DWORD index, Slot& slot, bool record_disconnect) {
    if (!slot.pad) return;
    close_dualsense_haptics(slot.haptics);
    SDL_CloseGamepad(slot.pad);
    slot.pad = nullptr;
    slot.haptics = nullptr;
    slot.haptics_checked = slot.using_haptics = false;
    slot.sony_dualsense = false;
    slot.family = ControllerFamily::Unknown;
    slot.last = {};
    slot.trigger_forces = {};
    slot.trigger_retry = 0;
    slot.impact_until = slot.light_retry = 0;
    slot.light_color = 0xffffffff;
    slot.vibration = {};
    if (slot.dynamic) {
        slot.product = 0;
        slot.sdl_vendor = 0;
        slot.sdl_product = 0;
        slot.matched_fallback = false;
    }
    if (record_disconnect) {
        slot.last_scan = GetTickCount64();
        pending_disconnected = true;
    }
    if (active_slot == index) {
        select_prompt_slot_locked(XUSER_MAX_COUNT);
    }
}

void release_disconnected_pad_locked(DWORD index, Slot& slot) {
    if (slot.pad && !SDL_GamepadConnected(slot.pad)) {
        reset_slot_pad_locked(index, slot, /*record_disconnect=*/true);
    }
}

void release_disconnected_pads_locked() {
    for (DWORD index = 0; index < slots.size(); ++index) {
        release_disconnected_pad_locked(index, slots[index]);
    }
    for (AuxPad& aux : aux_pads) {
        if (aux.pad && !SDL_GamepadConnected(aux.pad)) {
            SDL_CloseGamepad(aux.pad);
            aux = {};
        }
    }
}

bool is_id_assigned_locked(SDL_JoystickID id) {
    for (const Slot& other : slots) {
        if (other.pad && SDL_GetGamepadID(other.pad) == id) {
            return true;
        }
    }
    return false;
}

bool has_unassigned_matching_pad_locked(WORD target_vid, WORD target_pid) {
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    bool found = false;
    for (int i = 0; ids && i < count; ++i) {
        const SDL_JoystickID id = ids[i];
        if (!id || is_id_assigned_locked(id)) continue;
        const Uint16 vid = SDL_GetGamepadVendorForID(id);
        const Uint16 pid = SDL_GetGamepadProductForID(id);
        if ((vid == target_vid && pid == target_pid) || (target_vid != 0 && vid == target_vid)) {
            found = true;
            break;
        }
    }
    SDL_free(ids);
    return found;
}

bool find_pad_locked(DWORD index, DWORD product, bool allow_any) {
    release_disconnected_pads_locked();
    if (!SDL_HasGamepad()) {
        return false;
    }
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (!ids || count <= 0) {
        SDL_free(ids);
        return false;
    }

    Slot& slot = slots[index];
    const WORD target_vid = LOWORD(product);
    const WORD target_pid = HIWORD(product);
    const WORD prev_sdl_vid = slot.sdl_vendor;
    const WORD prev_sdl_pid = slot.sdl_product;
    const bool prev_fallback = slot.matched_fallback;

    const auto try_pass = [&](auto predicate, bool fallback_match) -> bool {
        for (int i = 0; i < count; ++i) {
            const SDL_JoystickID id = ids[i];
            if (!id || is_id_assigned_locked(id) || !predicate(id)) {
                continue;
            }
            SDL_Gamepad* pad = SDL_OpenGamepad(id);
            if (!pad) {
                continue;
            }
            // Refresh once after opening so initial resting axes/buttons are populated before seeding slot.last.
            SDL_UpdateGamepads();
            if (!SDL_GamepadConnected(pad)) {
                SDL_CloseGamepad(pad);
                continue;
            }
            const ControllerFamily family = family_of(pad);
            if (family == ControllerFamily::Unknown) {
                SDL_CloseGamepad(pad);
                continue;
            }
            release_aux_pad_id_locked(id);
            slot.pad = pad;
            slot.bound = true;
            slot.sdl_vendor = SDL_GetGamepadVendor(pad);
            slot.sdl_product = SDL_GetGamepadProduct(pad);
            slot.product = product ? product : MAKELONG(slot.sdl_vendor, slot.sdl_product);
            slot.matched_fallback = fallback_match;
            slot.family = family;
            slot.sony_dualsense = is_sony_dualsense(pad);
            slot.last = read_buttons(pad);
            ++slot.packet;
            pending_connected = true;
            if (active_slot == XUSER_MAX_COUNT && active_native_slot == XUSER_MAX_COUNT) {
                select_prompt_slot_locked(index);
            }
            return true;
        }
        return false;
    };

    bool found = false;
    // Pass 1: exact DirectInput VID:PID match.
    if (product != 0) {
        found = try_pass([&](SDL_JoystickID id) {
            return SDL_GetGamepadVendorForID(id) == target_vid &&
                   SDL_GetGamepadProductForID(id) == target_pid;
        }, false);
    }
    // Pass 1b: if reconnecting a previously fallback-matched slot, prefer its exact SDL VID:PID.
    if (!found && prev_fallback && (prev_sdl_vid || prev_sdl_pid)) {
        found = try_pass([&](SDL_JoystickID id) {
            return SDL_GetGamepadVendorForID(id) == prev_sdl_vid &&
                   SDL_GetGamepadProductForID(id) == prev_sdl_pid;
        }, true);
    }
    // Pass 2: same vendor ID (handles Bluetooth vs USB PID differences for the same controller family).
    if (!found && target_vid != 0) {
        found = try_pass([&](SDL_JoystickID id) {
            return SDL_GetGamepadVendorForID(id) == target_vid;
        }, true);
    }
    // Pass 3a: unassigned generic/XInput-reported gamepad when DirectInput VID:PID differs from SDL XInput.
    if (!found && allow_any && product != 0) {
        found = try_pass([](SDL_JoystickID id) {
            const Uint16 vid = SDL_GetGamepadVendorForID(id);
            return vid == 0 || vid == VendorMicrosoft;
        }, true);
    }
    // Pass 3b: any unassigned SDL3 gamepad (dynamic hot-plug or adapter/Bluetooth VID mismatch).
    if (!found && allow_any) {
        found = try_pass([](SDL_JoystickID) { return true; }, product != 0);
    }

    SDL_free(ids);
    return found;
}

Slot* connected_slot_locked(DWORD index, bool pump_if_scanning) {
    if (index >= slots.size() || !slots[index].bound) {
        return nullptr;
    }
    Slot& slot = slots[index];
    release_disconnected_pad_locked(index, slot);
    if (!slot.pad && SDL_WasInit(SDL_INIT_GAMEPAD)) {
        const ULONGLONG now = GetTickCount64();
        if (slot.last_scan == 0 || now - slot.last_scan >= HotplugScanMs) {
            slot.last_scan = now;
            if (pump_if_scanning) {
                pump_sdl_gamepads_locked(false);
            }
            find_pad_locked(index, slot.product, slot.dynamic || slot.matched_fallback);
        }
    }
    return &slot;
}

void sample_slot_locked(DWORD index, Slot& slot, DWORD now) {
    const XINPUT_GAMEPAD current = read_buttons(slot.pad);
    if (std::memcmp(&current, &slot.last, sizeof(current)) != 0) {
        const bool engaged = new_input(slot.last, current);
        slot.last = current;
        if (engaged) {
            if (feedback_focused) {
                pending_activity = true;
                select_prompt_slot_locked(index);
            } else if (active_slot == index) {
                select_prompt_slot_locked(index);
            }
        } else if (active_slot == index) {
            select_prompt_slot_locked(index);
        }
        ++slot.packet;
    }
    if (slot.vibration.wLeftMotorSpeed || slot.vibration.wRightMotorSpeed) {
        const bool haptics = write_dualsense_haptics(slot.haptics, slot.vibration);
        if (haptics != slot.using_haptics || (!haptics && now - slot.rumble_update >= RumbleRefreshMs)) {
            send_rumble(slot, slot.vibration, now);
        }
    }
    update_triggers(slot, now);
    update_light(slot, now, feedback_focused);
}

ControllerFamily identify_native_family_locked(DWORD index) {
    if (SDL_WasInit(SDL_INIT_GAMEPAD)) {
        int count = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&count);
        for (int i = 0; ids && i < count; ++i) {
            const SDL_JoystickID id = ids[i];
            if (id && SDL_GetGamepadPlayerIndexForID(id) == static_cast<int>(index)) {
                const ControllerFamily family = family_for_id(id);
                SDL_free(ids);
                return family != ControllerFamily::Unknown ? family : ControllerFamily::Xbox;
            }
        }
        SDL_free(ids);
    }
    return ControllerFamily::Xbox;
}

}  // namespace

ControllerBridgeLock::ControllerBridgeLock() {
    state_lock.lock();
}

ControllerBridgeLock::~ControllerBridgeLock() {
    state_lock.unlock();
}

bool initialize_controller_input() {
    std::lock_guard lock(state_lock);
    if (initialized && SDL_WasInit(SDL_INIT_GAMEPAD)) {
        return true;
    }
    wchar_t appdata[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"APPDATA", appdata, std::size(appdata));
    if (length && length < std::size(appdata)) {
        const auto ini = std::wstring(appdata) + L"\\Ubisoft\\Assassin's Creed 2\\AC2EnhancedPatch.ini";
        wireless_haptics_enabled = GetPrivateProfileIntW(L"Controllers", L"DualSenseBluetoothHaptics", 1, ini.c_str()) != 0;
    }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3_SIXAXIS_DRIVER, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, "auto");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        return false;
    }
    SDL_SetJoystickEventsEnabled(false);
    SDL_SetGamepadEventsEnabled(false);
    initialized = true;
    return true;
}

bool bind_controller(DWORD index, DWORD product) {
    if (index >= slots.size() || product == 0) {
        return false;
    }
    std::lock_guard lock(state_lock);
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) {
        return false;
    }
    pump_sdl_gamepads_locked(false);
    release_disconnected_pads_locked();
    Slot& slot = slots[index];
    if (slot.pad) {
        if (slot.product == product) {
            return true;
        }
        if (!slot.dynamic) {
            return false;
        }
        const WORD vid = LOWORD(product), pid = HIWORD(product);
        const bool current_exact = slot.sdl_vendor == vid && slot.sdl_product == pid;
        if (current_exact || !has_unassigned_matching_pad_locked(vid, pid)) {
            slot.product = product;
            slot.matched_fallback = !current_exact;
            return true;
        }
        reset_slot_pad_locked(index, slot, /*record_disconnect=*/false);
    }
    return find_pad_locked(index, product, /*allow_any=*/true);
}

bool bind_any_controller(DWORD index) {
    if (index >= slots.size()) {
        return false;
    }
    std::lock_guard lock(state_lock);
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) {
        return false;
    }
    pump_sdl_gamepads_locked(false);
    release_disconnected_pads_locked();
    Slot& slot = slots[index];
    if (slot.pad) {
        return true;
    }
    return find_pad_locked(index, slot.product, /*allow_any=*/true);
}

bool enable_dynamic_controller_slot(DWORD index) {
    if (index >= slots.size()) {
        return false;
    }
    std::lock_guard lock(state_lock);
    Slot& slot = slots[index];
    slot.bound = true;
    slot.dynamic = true;
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) {
        slot.last_scan = 0;
        return true;
    }
    pump_sdl_gamepads_locked(false);
    release_disconnected_pads_locked();
    if (!slot.pad) {
        slot.last_scan = GetTickCount64();
        find_pad_locked(index, slot.product, /*allow_any=*/true);
    }
    return true;
}

ControllerFamily active_controller_family() {
    return active_controller_prompt().family;
}

ControllerPromptState active_controller_prompt() {
    const DWORD state = prompt_state.load(std::memory_order_relaxed);
    return {static_cast<ControllerFamily>(state >> 24), state & 0xffffff};
}

ControllerActivity poll_controller_activity() {
    std::lock_guard lock(state_lock);
    ControllerActivity result{};
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) {
        result.family = active_controller_family();
        return result;
    }

    pump_sdl_gamepads_locked(/*flush_events=*/true);
    release_disconnected_pads_locked();

    const bool has_now = SDL_HasGamepad();
    const bool newly_present = has_now && !had_sdl_gamepad;
    had_sdl_gamepad = has_now;

    const ULONGLONG now64 = GetTickCount64();
    const DWORD now32 = GetTickCount();

    for (DWORD index = 0; index < slots.size(); ++index) {
        Slot& slot = slots[index];
        if (!slot.bound || slot.pad) continue;
        if (newly_present || slot.last_scan == 0 || now64 - slot.last_scan >= HotplugScanMs) {
            slot.last_scan = now64;
            find_pad_locked(index, slot.product, slot.dynamic || slot.matched_fallback);
        }
    }

    for (DWORD index = 0; index < slots.size(); ++index) {
        Slot& slot = slots[index];
        if (!slot.pad) continue;
        result.connected_mask |= (1u << index);
        sample_slot_locked(index, slot, now32);
    }

    result.connected = (result.connected_mask != 0) || has_now || (active_native_slot < native_states.size());
    result.active_input = feedback_focused && pending_activity;
    pending_activity = false;
    result.just_connected = pending_connected;
    pending_connected = false;
    result.just_disconnected = pending_disconnected;
    pending_disconnected = false;
    result.family = active_controller_family();
    return result;
}

ControllerSlotInfo controller_slot_info(DWORD index) {
    if (index >= slots.size()) {
        return {};
    }
    std::lock_guard lock(state_lock);
    const Slot& slot = slots[index];
    const bool connected = slot.pad && SDL_GamepadConnected(slot.pad);
    const WORD vid = slot.sdl_vendor ? slot.sdl_vendor : LOWORD(slot.product);
    const WORD pid = slot.sdl_product ? slot.sdl_product : HIWORD(slot.product);
    return {slot.bound, slot.dynamic, connected, vid, pid, connected ? slot.family : ControllerFamily::Unknown};
}

unsigned snapshot_connected_gamepads(ConnectedGamepadSnapshot* out, unsigned max_count) {
    if (!out || max_count == 0) {
        return 0;
    }
    std::lock_guard lock(state_lock);
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) {
        return 0;
    }
    pump_sdl_gamepads_locked(false);
    release_disconnected_pads_locked();

    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (!ids || count <= 0) {
        SDL_free(ids);
        return 0;
    }

    unsigned written = 0;
    for (int i = 0; i < count && written < max_count; ++i) {
        const SDL_JoystickID id = ids[i];
        if (!id) continue;
        SDL_Gamepad* pad = nullptr;
        ControllerFamily family = ControllerFamily::Unknown;

        for (const Slot& slot : slots) {
            if (slot.pad && SDL_GetGamepadID(slot.pad) == id) {
                pad = slot.pad;
                family = slot.family;
                break;
            }
        }
        if (!pad) {
            for (const AuxPad& aux : aux_pads) {
                if (aux.pad && aux.id == id) {
                    pad = aux.pad;
                    family = aux.family;
                    break;
                }
            }
        }
        if (!pad) {
            for (AuxPad& aux : aux_pads) {
                if (!aux.pad) {
                    pad = SDL_OpenGamepad(id);
                    if (pad) {
                        SDL_UpdateGamepads();
                        if (!SDL_GamepadConnected(pad)) {
                            SDL_CloseGamepad(pad);
                            pad = nullptr;
                            break;
                        }
                        family = family_of(pad);
                        aux = {pad, id, family};
                    }
                    break;
                }
            }
        }
        if (!pad) continue;
        out[written++] = {static_cast<DWORD>(id), read_buttons(pad).wButtons, family};
    }

    SDL_free(ids);
    return written;
}

void release_snapshot_gamepads() {
    std::lock_guard lock(state_lock);
    release_all_aux_pads_locked();
}

void controller_feedback_focus(bool focused) {
    if (feedback_focused_hint.load(std::memory_order_acquire) == focused) return;
    std::lock_guard lock(state_lock);
    if (feedback_focused == focused) return;
    feedback_focused = focused;
    feedback_focused_hint.store(focused, std::memory_order_release);
    if (!focused) {
        pending_activity = false;
    }
    publish_prompt_state_locked();
    const DWORD now = GetTickCount();
    if (focused) {
        for (Slot& slot : slots) {
            if (slot.pad) {
                slot.light_retry = 0;
                update_light(slot, now, true);
            }
        }
        return;
    }
    for (Slot& slot : slots) {
        if (slot.pad) {
            if (slot.vibration.wLeftMotorSpeed || slot.vibration.wRightMotorSpeed ||
                slot.trigger_forces != DualSenseTriggerForces{} || slot.using_haptics) {
                slot.trigger_retry = 0;
                send_rumble(slot, {}, now);
            }
            slot.impact_until = 0;
            slot.light_retry = 0;
            update_light(slot, now, false);
        }
    }
}

void silence_controller_feedback() {
    std::lock_guard lock(state_lock);
    const DWORD now = GetTickCount();
    for (Slot& slot : slots) {
        if (!slot.pad) continue;
        if (slot.vibration.wLeftMotorSpeed || slot.vibration.wRightMotorSpeed ||
            slot.trigger_forces != DualSenseTriggerForces{} || slot.using_haptics) {
            slot.trigger_retry = 0;
            send_rumble(slot, {}, now);
        }
        if (slot.impact_until) {
            slot.impact_until = 0;
            slot.light_retry = 0;
            update_light(slot, now, feedback_focused);
        }
    }
}

void stop_controller_feedback() {
    std::lock_guard lock(state_lock);
    const DWORD now = GetTickCount();
    for (Slot& slot : slots) {
        if (slot.pad && (slot.vibration.wLeftMotorSpeed || slot.vibration.wRightMotorSpeed ||
                         slot.trigger_forces != DualSenseTriggerForces{} || slot.using_haptics)) {
            slot.trigger_retry = 0;
            send_rumble(slot, {}, now);
        }
        close_dualsense_haptics(slot.haptics);
        slot.haptics = nullptr;
        slot.haptics_checked = slot.using_haptics = false;
        if (slot.pad) {
            slot.light_retry = 0;
            update_light(slot, now, false);
        }
    }
    release_all_aux_pads_locked();
}

DWORD controller_state(DWORD index, XINPUT_STATE* state) {
    std::lock_guard lock(state_lock);
    if (index >= slots.size() || !slots[index].bound) {
        return ERROR_NOT_FOUND;
    }
    pump_sdl_gamepads_locked(false);
    Slot* slot = connected_slot_locked(index, /*pump_if_scanning=*/false);
    if (!state || !slot->pad) {
        return state ? ERROR_DEVICE_NOT_CONNECTED : ERROR_BAD_ARGUMENTS;
    }
    sample_slot_locked(index, *slot, GetTickCount());
    *state = {slot->packet, slot->last};
    return ERROR_SUCCESS;
}

void observe_native_controller(DWORD index, const XINPUT_STATE& state) {
    if (index >= native_states.size()) {
        return;
    }
    std::lock_guard lock(state_lock);
    native_connected[index] = true;
    const bool engaged = new_input(native_states[index], state.Gamepad);
    native_states[index] = state.Gamepad;
    if (engaged) {
        if (feedback_focused) {
            pending_activity = true;
            select_native_prompt_slot_locked(index, identify_native_family_locked(index));
        } else if (active_native_slot == index) {
            publish_prompt_state_locked();
        }
    } else if (active_native_slot == index) {
        publish_prompt_state_locked();
    }
}

void observe_native_controller_disconnected(DWORD index) {
    if (index >= native_states.size()) {
        return;
    }
    std::lock_guard lock(state_lock);
    if (!native_connected[index] && active_native_slot != index) {
        return;
    }
    native_connected[index] = false;
    native_states[index] = {};
    pending_disconnected = true;
    if (active_native_slot == index) {
        active_native_slot = XUSER_MAX_COUNT;
        active_native_family = ControllerFamily::Unknown;
        publish_prompt_state_locked();
    }
}

DWORD controller_capabilities(DWORD index, DWORD, XINPUT_CAPABILITIES* capabilities) {
    std::lock_guard lock(state_lock);
    Slot* slot = connected_slot_locked(index, /*pump_if_scanning=*/true);
    if (!slot) {
        return ERROR_NOT_FOUND;
    }
    if (!capabilities || !slot->pad) {
        return capabilities ? ERROR_DEVICE_NOT_CONNECTED : ERROR_BAD_ARGUMENTS;
    }
    *capabilities = {};
    capabilities->Type = XINPUT_DEVTYPE_GAMEPAD;
    capabilities->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
    capabilities->Gamepad = {0xf3ff, 255, 255, 32767, 32767, 32767, 32767};
    if (has_rumble(slot->pad)) {
        capabilities->Flags |= XINPUT_CAPS_FFB_SUPPORTED;
        capabilities->Vibration = {65535, 65535};
    }
    return ERROR_SUCCESS;
}

DWORD controller_vibration(DWORD index, const XINPUT_VIBRATION* vibration) {
    std::lock_guard lock(state_lock);
    Slot* slot = connected_slot_locked(index, /*pump_if_scanning=*/true);
    if (!slot) {
        return ERROR_NOT_FOUND;
    }
    if (!vibration || !slot->pad) {
        return vibration ? ERROR_DEVICE_NOT_CONNECTED : ERROR_BAD_ARGUMENTS;
    }
    if (!has_rumble(slot->pad)) {
        return ERROR_NOT_SUPPORTED;
    }
    const DWORD now = GetTickCount();
    const bool sent = send_rumble(*slot, feedback_focused ? *vibration : XINPUT_VIBRATION{}, now);
    update_light(*slot, now, feedback_focused);
    return sent ? ERROR_SUCCESS : ERROR_GEN_FAILURE;
}
