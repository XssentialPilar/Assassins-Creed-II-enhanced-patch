#include "coop_keys.h"
#include <array>
#include <atomic>

namespace coop {
namespace {
constexpr std::array<int,4> Keys{VK_F7,VK_F8,VK_F9,VK_F10};
std::atomic<HWND> target{};
std::atomic<unsigned> pressed{}, pending{};
HHOOK hook{};
unsigned sampled{};

unsigned command(int key, bool ctrl, bool alt) {
    switch (key) {
        case VK_F7:  return Ready;
        case VK_F8:  return ctrl && alt ? Toggle : 0;
        case VK_F9:  return ctrl ? Leave : Join;
        case VK_F10: return Select;
        default:     return 0;
    }
}
void input(unsigned i, bool down, bool ctrl, bool alt) {
    const unsigned bit = 1u << i;
    if (!down) {
        pressed.fetch_and(~bit);
    } else if (!(pressed.fetch_or(bit) & bit)) {
        pending.fetch_or(command(Keys[i],ctrl,alt));
    }
}
LRESULT CALLBACK observe(int code, WPARAM arg, LPARAM data) {
    if (code == HC_ACTION) {
        const auto& m = *reinterpret_cast<const CWPSTRUCT*>(data);
        if (m.hwnd == target.load()) {
            if (m.message == WM_KILLFOCUS) { pending = 0; pressed = 0; }
            const bool down = m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN;
            const bool up = m.message == WM_KEYUP || m.message == WM_SYSKEYUP;
            if (up || (down && !(m.lParam & (1u<<30)))) {
                for (unsigned i=0; i<Keys.size(); ++i) {
                    if (m.wParam != static_cast<WPARAM>(Keys[i])) continue;
                    input(i,down, GetKeyState(VK_CONTROL)<0, GetKeyState(VK_MENU)<0 || (m.lParam & (1u<<29)));
                    break;
                }
            }
        }
    }
    return CallNextHookEx(nullptr,code,arg,data);
}
}

void release_lobby_keys() {
    target = nullptr;
    if (hook) UnhookWindowsHookEx(hook);
    hook = nullptr;
    sampled = pending = pressed = 0;
}
unsigned lobby_key_edges(HWND game_window, bool focused) {
    if (!focused || !game_window) {
        pending = pressed = sampled = 0;
        return 0;
    }
    if (target.load() != game_window) {
        release_lobby_keys();
        DWORD pid{};
        const DWORD thread = GetWindowThreadProcessId(game_window,&pid);
        if (!thread || pid != GetCurrentProcessId()) return 0;
        target = game_window;
        // Observe dispatched key transitions on our own game window's UI thread.
        // Brief taps survive until Present even when both messages arrive in one frame.
        hook = SetWindowsHookExW(WH_CALLWNDPROC,observe,nullptr,thread);
        for (unsigned i=0; i<Keys.size(); ++i)
            if (GetAsyncKeyState(Keys[i]) < 0) sampled |= 1u<<i;
        pressed = sampled;
    }
    // Some exclusive input paths only expose the physical state. Merge their
    // transitions with the window's, so a held key is applied once.
    const bool ctrl = GetAsyncKeyState(VK_CONTROL)<0, alt = GetAsyncKeyState(VK_MENU)<0;
    for (unsigned i=0; i<Keys.size(); ++i) {
        const unsigned bit = 1u<<i;
        const bool down = GetAsyncKeyState(Keys[i])<0;
        if (down != bool(sampled & bit)) {
            input(i,down,ctrl,alt);
            sampled ^= bit;
        }
    }
    return pending.exchange(0);
}
}
