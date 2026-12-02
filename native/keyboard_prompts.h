#pragma once

#include "controller_prompts.h"

#include <array>
#include <atomic>
#include <string>

using KeyBindings = std::array<int, static_cast<unsigned>(PromptButton::Count)>;

bool read_keyboard_profile(const wchar_t* ini_path, KeyBindings& bindings);
enum class LiveKeyboardProfile { Unavailable, Keyboard, Other };
bool supports_live_keyboard_profiles(std::uintptr_t image);
LiveKeyboardProfile read_live_keyboard_profile(std::uintptr_t image, KeyBindings& bindings);
std::wstring input_label(int binding, HKL layout = nullptr);
UINT keyboard_virtual_key(int binding, HKL layout = nullptr);

enum class InputSwitchOutcome { None, ToController, ToKeyboard, ExternalChange };

struct InputSwitchDecision {
    InputSwitchOutcome outcome{};
    DWORD previous_slot{};
    DWORD current_slot{};
    bool silence_feedback{};
    bool from_disconnect{};
};

struct InputSwitchInputs {
    bool focused{};
    bool controller_connected{};
    bool controller_active{};
    bool controller_buttons_held{};
    bool controller_disconnected{};
    bool kbm_active{};
    ULONGLONG now{};
};

// Decide whether AC2's startup loop should skip selecting a PadXenon (kind == 2) slot.
inline bool should_skip_startup_pad_select(DWORD kind, bool physical_controller_connected) {
    return kind == 2 && !physical_controller_connected;
}

class LiveInputSwitcher {
public:
    static constexpr DWORD InvalidSlot = 8;

    void remember_kbm_slot(DWORD slot);
    DWORD last_kbm_slot() const { return last_kbm_slot_; }
    InputSwitchDecision step(void* profiles, const InputSwitchInputs& inputs);

private:
    DWORD last_kbm_slot_{0};
    DWORD last_observed_slot_{InvalidSlot};
    ULONGLONG manual_hold_until_{0};
};

class KeyboardPrompts {
public:
    KeyboardPrompts();
    void update(std::uintptr_t image = 0);
    void refresh_live(std::uintptr_t image = 0);
    bool keyboard_selected() const { return keyboard_selected_; }
    bool enabled() const { return enabled_; }
    bool focused() const { return focused_; }
    HKL layout() const { return layout_.load(std::memory_order_relaxed); }
    int binding(PromptButton button) const;
    bool pressed(PromptButton button) const { return pressed_[static_cast<unsigned>(button)].load(std::memory_order_relaxed); }
    const wchar_t* notice() const;

private:
    void install_bindings(const KeyBindings& current, bool keyboard);
    void refresh_pressed_states();
    std::wstring game_ini_, patch_ini_;
    std::array<std::atomic<int>, static_cast<unsigned>(PromptButton::Count)> bindings_{};
    std::array<std::atomic<bool>, static_cast<unsigned>(PromptButton::Count)> pressed_{};
    std::array<UINT, static_cast<unsigned>(PromptButton::Count)> keys_{};
    std::uintptr_t image_{};
    std::atomic<HKL> layout_{};
    ULONGLONG next_read_{}, next_shortcut_{}, notice_until_{};
    WIN32_FILE_ATTRIBUTE_DATA last_read_{};
    HWND foreground_window_{};
    std::atomic<bool> keyboard_selected_{}, enabled_{true};
    bool initialized_{}, have_file_{}, have_live_{}, shortcut_down_{}, focused_{};
};
