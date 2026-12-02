#include <winsock2.h>
#include <ws2tcpip.h>
#include "coop_lobby.h"
#include "coop_keys.h"
#include "controller_bridge.h"
#include <algorithm>
#include <cwchar>

namespace coop {
namespace {

void apply(Seats& seats, std::uint32_t device, unsigned edges) {
    // A single sample can have multiple edges. Leaving takes precedence.
    if (edges & Leave) seats.input(device, Action::Leave);
    else if (edges & Join) seats.input(device, Action::Join);
    else if (edges & Select) seats.input(device, Action::Select);
    else if (edges & Ready) seats.input(device, Action::Ready);
}
unsigned buttons(WORD xinput_buttons) {
    return ((xinput_buttons & XINPUT_GAMEPAD_START) ? Join : 0) |
           ((xinput_buttons & XINPUT_GAMEPAD_LEFT_SHOULDER) ? Select : 0) |
           ((xinput_buttons & XINPUT_GAMEPAD_A) ? Ready : 0) |
           ((xinput_buttons & XINPUT_GAMEPAD_BACK) ? Leave : 0);
}
bool read_link(const std::wstring& ini, LinkConfig& config) {
    wchar_t mode[16]{}, address[64]{}, key[64]{};
    GetPrivateProfileStringW(L"Coop",L"Mode",L"local",mode,std::size(mode),ini.c_str());
    if (!_wcsicmp(mode,L"local")) return true;
    if (!_wcsicmp(mode,L"host")) config.mode = Mode::Host;
    else if (!_wcsicmp(mode,L"guest")) config.mode = Mode::Guest;
    else return false;
    GetPrivateProfileStringW(L"Coop",L"Address",L"",address,std::size(address),ini.c_str());
    if (InetPtonW(AF_INET,address,&config.address) != 1) return false;
    const auto port = GetPrivateProfileIntW(L"Coop",L"Port",33231,ini.c_str());
    if (!port || port > 65535) return false;
    config.port = static_cast<std::uint16_t>(port);
    GetPrivateProfileStringW(L"Coop",L"Key",L"",key,std::size(key),ini.c_str());
    if (std::wcslen(key) != 32) return false;
    for (unsigned i=0; i<32; ++i) {
        wchar_t c = key[i];
        if (c >= L'A' && c <= L'F') c += L'a'-L'A';
        int digit = c >= L'0' && c <= L'9' ? c-L'0' : c >= L'a' && c <= L'f' ? c-L'a'+10 : -1;
        if (digit < 0) return false;
        config.key[i/2] = static_cast<std::uint8_t>(16*config.key[i/2]+digit);
    }
    return true;
}
std::wstring seat_line(int number, bool joined, Character character, bool ready, const wchar_t* device) {
    std::wstring s = number == 1 ? L"J1  " : L"J2  ";
    if (!joined) return s+L"—  disponible";
    return s+(character == Character::Ezio ? L"Ezio" : L"Asesino")+L" · "+device+
           (ready ? L" · Listo" : L"");
}
}

Lobby::~Lobby() { leave(); release_lobby_keys(); }
void Lobby::leave() {
    pads_ = {};
    release_snapshot_gamepads();
    link_.close();
    active_ = false;
    local_pose_ = {};
    lines_ = {};
}
void Lobby::enter(std::uintptr_t image, unsigned code_rva, unsigned code_size, unsigned image_size) {
    LinkConfig config{};
    network_error_ = !read_link(ini_,config);
    mode_ = config.mode;
    if (!network_error_ && mode_ != Mode::Local) network_error_ = !link_.open(config);
    SecureZeroMemory(config.key.data(),config.key.size());
    seats_ = Seats(mode_ == Mode::Local ? 2 : 1);
    if (!reader_checked_) {
        reader_.initialize(image,code_rva,code_size,image_size);
        reader_checked_ = true;
    }
    active_ = true;
    next_update_ = 0;
    previously_focused_ = false;
}
void Lobby::update_pads(bool accept) {
    std::array<ConnectedGamepadSnapshot, 8> snapshots{};
    const unsigned count = snapshot_connected_gamepads(snapshots.data(), static_cast<unsigned>(snapshots.size()));
    for (auto& p : pads_) {
        if (!p.id) continue;
        const bool still_connected = std::any_of(snapshots.begin(), snapshots.begin() + count,
            [id = p.id](const ConnectedGamepadSnapshot& s) { return s.instance_id == id; });
        if (!still_connected) {
            seats_.input(p.id, Action::Leave);
            p = {};
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        const DWORD id = snapshots[i].instance_id;
        if (!id || id == Keyboard) continue;
        const unsigned held = buttons(snapshots[i].buttons);
        auto existing = std::find_if(pads_.begin(), pads_.end(),
            [id](const Pad& p) { return p.id == id; });
        if (existing == pads_.end()) {
            auto free_slot = std::find_if(pads_.begin(), pads_.end(),
                [](const Pad& p) { return p.id == 0; });
            if (free_slot != pads_.end()) *free_slot = {id, held};
            continue;
        }
        if (accept) apply(seats_, existing->id, held & ~existing->held);
        existing->held = held;
    }
}
void Lobby::update_lines() {
    lines_[0] = network_error_ ? L"Sala · revisar AC2Coop.ini" :
        mode_ == Mode::Local ? L"Sala local · Ctrl+Alt+F8 salir" :
        link_.connected() ? L"Sala LAN · conectada" : mode_ == Mode::Host ? L"Sala LAN · esperando invitado" : L"Sala LAN · buscando anfitrión";
    for (int i=0; i<2; ++i) {
        const bool peer = (mode_ == Mode::Guest && i == 0) || (mode_ == Mode::Host && i == 1);
        const auto& s = seats_[mode_ == Mode::Local ? i : 0];
        const auto& r = link_.remote();
        lines_[i+1] = peer ? seat_line(i+1,r.joined,r.character,r.ready,L"Red") :
            seat_line(i+1,s.device != 0,s.character,s.ready,s.device == Keyboard ? L"Teclado" : L"Mando");
    }
    if (link_.connected() && link_.remote().pose.present) {
        const auto& p = link_.remote().pose;
        wchar_t text[80]{};
        swprintf(text,std::size(text),L"Aliado  %.0f / %.0f / %.0f",p.x,p.y,p.z);
        lines_[3] = text;
    } else if (mode_ == Mode::Local && seats_[0].ready && seats_[1].ready) {
        lines_[3] = L"Dos listos · actor J2 pendiente";
    } else if (!seats_[0].device || (mode_ == Mode::Local && !seats_[1].device)) {
        lines_[3] = L"Unirse · F9 o Start";
    } else {
        lines_[3] = L"Elegir F10/L1 · Listo F7/A";
    }
}
void Lobby::frame(bool focused, std::uintptr_t image, unsigned code_rva, unsigned code_size, unsigned image_size) {
    bool start_open = false;
    if (!configured_) {
        configured_ = true;
        wchar_t path[MAX_PATH]{};
        auto length = GetModuleFileNameW(nullptr,path,std::size(path));
        if (length && length < std::size(path)) {
            ini_ = path;
            ini_.resize(ini_.find_last_of(L"\\/")+1);
            ini_ += L"AC2Coop.ini";
            start_open = GetPrivateProfileIntW(L"Coop",L"StartOpen",0,ini_.c_str()) == 1;
        }
    }
    const unsigned keys = lobby_key_edges(focused ? GetForegroundWindow() : nullptr, focused);
    if (start_open || (focused && previously_focused_ && (keys & Toggle))) {
        if (active_) leave();
        else enter(image,code_rva,code_size,image_size);
    }
    const bool accept = focused && previously_focused_;
    previously_focused_ = focused;
    if (!active_) return;
    const auto now = GetTickCount64();
    if (accept) apply(seats_,Keyboard,keys);
    update_pads(accept);
    if (now >= next_update_) {
        next_update_ = now+100;
        local_pose_ = reader_.sample();
        const auto& s = seats_[0];
        if (mode_ != Mode::Local && !network_error_)
            link_.tick(now,{s.device != 0,s.ready,s.character,local_pose_});
        update_lines();
    }
}
} // namespace coop
