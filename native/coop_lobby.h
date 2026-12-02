#pragma once
#include "coop_link.h"
#include <SDL3/SDL.h>
#include <array>
#include <string>

namespace coop {
class Lobby {
public:
    ~Lobby();
    Lobby() = default;
    Lobby(const Lobby&) = delete;
    Lobby& operator=(const Lobby&) = delete;
    void frame(bool focused, std::uintptr_t image, unsigned code_rva, unsigned code_size, unsigned image_size);
    bool active() const { return active_; }
    bool linked() const { return link_.connected(); }
    bool have_actor() const { return local_pose_.present; }
    bool have_peer_actor() const { return link_.remote().pose.present; }
    const std::array<std::wstring,4>& lines() const { return lines_; }
private:
    struct Pad { DWORD id{}; unsigned held{}; };
    void enter(std::uintptr_t image, unsigned code_rva, unsigned code_size, unsigned image_size);
    void leave();
    void update_pads(bool accept);
    void update_lines();
    Seats seats_;
    Link link_;
    PlayerReader reader_;
    std::array<Pad, 8> pads_{};
    std::array<std::wstring,4> lines_;
    std::wstring ini_;
    Pose local_pose_{};
    Mode mode_{Mode::Local};
    bool configured_{}, active_{}, reader_checked_{}, network_error_{}, previously_focused_{};
    std::uint64_t next_update_{};
};
} // namespace coop
