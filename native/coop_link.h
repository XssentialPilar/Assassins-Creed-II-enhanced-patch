#pragma once
#include "coop_session.h"

namespace coop {
enum class Mode { Local, Host, Guest };
struct LinkConfig {
    Mode mode{Mode::Local};
    std::uint32_t address{};  // IPv4 in network byte order
    std::uint16_t port{};
    std::array<std::uint8_t, 16> key{};
};
struct PeerState {
    bool joined{}, ready{};
    Character character{};
    Pose pose{};
};

class Link {
public:
    Link() = default;
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;
    ~Link() { close(); }
    bool open(const LinkConfig& config);
    void close();
    void tick(std::uint64_t now, const PeerState& local);
    bool connected() const { return connected_; }
    const PeerState& remote() const { return remote_; }
    std::uint16_t bound_port() const;
private:
    LinkConfig config_{};
    std::uintptr_t socket_{UINTPTR_MAX};
    void* algorithm_{};
    std::uint64_t nonce_{}, peer_nonce_{}, sequence_{}, received_{}, last_heard_{}, next_send_{};
    std::uint32_t peer_address_{};
    std::uint16_t peer_port_{};
    bool connected_{};
    PeerState remote_{};
    void forget_peer();
};
} // namespace coop
