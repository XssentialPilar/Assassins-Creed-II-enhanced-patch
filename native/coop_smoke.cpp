#include <winsock2.h>
#include "coop_lobby.h"
#include "coop_keys.h"
#include <cstdio>
#include <cstring>
#include <limits>

namespace {
using namespace coop;
bool seats_test() {
    Seats s;
    s.input(17,Action::Ready);
    s.input(Keyboard,Action::Join);
    s.input(Keyboard,Action::Join);
    s.input(17,Action::Join);
    s.input(21,Action::Join);
    s.input(17,Action::Ready);
    if (s[0].device != Keyboard || s[1].device != 17 || s[0].ready || !s[1].ready) return false;
    s.input(17,Action::Select);
    if (s[1].ready || s[1].character != Character::Ezio) return false;
    s.input(Keyboard,Action::Leave);
    s.input(21,Action::Join);
    return s[0].device == 21 && s[1].device == 17;
}
bool reader_test() {
    constexpr unsigned size = 0x2190000, code = 0x18a4000;
    auto* memory = static_cast<unsigned char*>(VirtualAlloc(nullptr,size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if (!memory) return false;
    const auto base = reinterpret_cast<std::uintptr_t>(memory);
    auto ptr = [&](unsigned at, unsigned target) { auto p = base+target; std::memcpy(memory+at,&p,sizeof(p)); };
    ptr(0x14a55,0x18a6fc8);
    const unsigned match = 0x11000-4;
    unsigned char op[]{0x8b,0x0d,0,0,0,0,0x8a,0x41,0x2c,0x84,0xc0};
    std::memcpy(memory+match,op,sizeof(op));
    constexpr unsigned root = 0x1c70000, m=root+0x100, l=m+0x100, h=l+0x100;
    constexpr unsigned b=h+0x100, e=b+0x100, w=e+0x100;
    ptr(match+2,root);
    PlayerReader reader;
    reader.initialize(base,0x1000,code,size);
    bool ok = reader.supported() && !reader.sample().present;
    ptr(root,m); ptr(m+0x20,l); ptr(l+0x18,h); ptr(h,b);
    ptr(b,0x1a07898); ptr(b+8,e); ptr(e,0x18b3720); ptr(e+0x6c,w); ptr(w,0x18ab51c);
    float pos[]{-2,12,37.5f};
    std::memcpy(memory+e+0x40,pos,sizeof(pos));
    auto p = reader.sample();
    ok = ok && p.present && p.x == -2 && p.y == 12 && p.z == 37.5f;
    pos[0] = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(memory+e+0x40,pos,sizeof(pos));
    ok = ok && !reader.sample().present;
    std::memset(memory+e+0x6c,0,4);
    ok = ok && !reader.sample().present;
    std::memcpy(memory+0x21000,op,sizeof(op));
    ptr(0x21002,root+4);
    reader.initialize(base,0x1000,code,size);
    ok = ok && !reader.supported();
    VirtualFree(memory,0,MEM_RELEASE);
    return ok;
}
bool network_test() {
    Link host, guest, stranger;
    LinkConfig config{Mode::Host,htonl(INADDR_LOOPBACK),0,{}};
    config.key.fill(0x65);
    if (!host.open(config)) return false;
    config.port = host.bound_port();
    config.mode = Mode::Guest;
    config.key[0] ^= 1;
    if (!stranger.open(config)) return false;
    const PeerState ezio{true,true,Character::Ezio,{10,2,45,true}};
    PeerState other{true,false,Character::Assassin,{-7,3,-2,true}};
    std::uint64_t now=1;
    const auto step = [&](Link& client, unsigned count) {
        for (unsigned n=0;n<count;++n) {
            client.tick(now,other); host.tick(now,ezio);
            now+=100; Sleep(1);
        }
    };
    step(stranger,12);
    if (host.connected() || stranger.connected()) return false;
    config.key[0] ^= 1;
    if (!guest.open(config)) return false;
    step(guest,12);
    if (!guest.connected() || !host.connected() || !guest.remote().ready ||
        guest.remote().pose.z != 45 || !host.remote().pose.present ||
        host.remote().pose.x != -7 || host.remote().character != Character::Assassin) return false;
    other.pose.x = 811; other.ready = true;
    step(guest,4);
    if (host.remote().pose.x != 811 || !host.remote().ready) return false;
    other = {};
    step(guest,4);
    if (host.remote().pose.present || host.remote().joined) return false;
    guest.close();
    host.tick(now+4000,ezio);
    if (host.connected() || host.remote().ready) return false;
    now+=4200;
    if (!guest.open(config)) return false;
    step(guest,12);
    return host.connected() && guest.connected();
}

bool quick_key_test() {
    HWND window = CreateWindowExW(0,L"STATIC",L"AC2 lobby test",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    if (!window) return false;
    lobby_key_edges(window,true);
    SendMessageW(window,WM_KEYDOWN,VK_F7,1);
    SendMessageW(window,WM_KEYDOWN,VK_F7,1u<<30);
    SendMessageW(window,WM_KEYUP,VK_F7,0);
    bool ok = lobby_key_edges(window,true) == Ready && !lobby_key_edges(window,true);
    SendMessageW(window,WM_KEYDOWN,VK_F9,1);
    SendMessageW(window,WM_KEYUP,VK_F9,0);
    ok = ok && !lobby_key_edges(window,false) && !lobby_key_edges(window,true);
    release_lobby_keys();
    DestroyWindow(window);
    return ok;
}
bool virtual_pads_test() {
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return false;
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "AC2 co-op virtual controller";
    const auto first = SDL_AttachVirtualJoystick(&desc);
    const auto second = SDL_AttachVirtualJoystick(&desc);
    auto* p1 = SDL_OpenJoystick(first);
    auto* p2 = SDL_OpenJoystick(second);
    bool ok = first && second && first != second && p1 && p2;
    {
        Lobby lobby;
        auto frame = [&] { lobby.frame(true,0,0,0,0); };
        frame(); frame();
        ok = ok && lobby.active();
        auto press = [&](SDL_Joystick* pad, SDL_GamepadButton button) {
            if (!ok) return;
            ok = SDL_SetJoystickVirtualButton(pad,button,true);
            Sleep(115); frame();
            ok = ok && SDL_SetJoystickVirtualButton(pad,button,false);
            frame();
        };
        press(p1,SDL_GAMEPAD_BUTTON_START); press(p2,SDL_GAMEPAD_BUTTON_START);
        ok = ok && lobby.lines()[1].find(L"Ezio") != std::wstring::npos &&
             lobby.lines()[2].find(L"Asesino") != std::wstring::npos;
        press(p2,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        press(p2,SDL_GAMEPAD_BUTTON_SOUTH);
        ok = ok && lobby.lines()[2].find(L"Ezio") != std::wstring::npos &&
             lobby.lines()[2].find(L"Listo") != std::wstring::npos &&
             lobby.lines()[1].find(L"Listo") == std::wstring::npos;
        press(p1,SDL_GAMEPAD_BUTTON_SOUTH);
        ok = ok && lobby.lines()[3].find(L"Dos listos") != std::wstring::npos;
        if (second) SDL_DetachVirtualJoystick(second);
        Sleep(115); frame();
        ok = ok && lobby.lines()[2].find(L"disponible") != std::wstring::npos &&
             lobby.lines()[1].find(L"Listo") != std::wstring::npos;
    }
    if (p1) SDL_CloseJoystick(p1);
    if (p2) SDL_CloseJoystick(p2);
    if (first) SDL_DetachVirtualJoystick(first);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    return ok;
}
}

int main(int argc, char** argv) {
    unsigned errors = 0;
    const auto test = [&](const char* name, bool success) {
        std::printf("%s  %s\n", success ? "PASS" : "FAIL", name);
        if (!success) ++errors;
    };
    test("independent seat ownership, ready, character, leave",seats_test());
    test("tap between frames, repeat suppression and loss of focus",quick_key_test());
    test("native reader layout fixture, loading, invalid data, ambiguity",reader_test());
    test("real UDP loopback, wrong key, both poses, leave, timeout and rejoin",network_test());
    if (argc == 2 && std::strcmp(argv[1],"--virtual-pads") == 0)
        test("two SDL pads through the in-game lobby, selection, ready and unplug",virtual_pads_test());
    return errors ? 1 : 0;
}
