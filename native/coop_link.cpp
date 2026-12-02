#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#include "coop_link.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace coop {
namespace {
// Fixed wire format, little endian on the supported x86 game build. Each
// datagram carries the latest complete state, including menu/loading absence.
static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);
struct Message {
    std::uint32_t version;
    std::uint8_t flags, character;
    std::uint16_t reserved;
    std::uint64_t sender, recipient, sequence;
    float x,y,z;
    std::uint32_t padding;
    std::array<UCHAR,32> tag;
};
static_assert(offsetof(Message, tag) == 48 && sizeof(Message) == 80);
constexpr std::uint32_t Version = 0x01433241;
constexpr std::uint64_t Timeout = 3500;

bool sign(void* algorithm, std::array<UCHAR,16>& key, Message& m, std::array<UCHAR,32>& digest) {
    BCRYPT_HASH_HANDLE hash{};
    if (BCryptCreateHash(algorithm,&hash,nullptr,0,key.data(),key.size(),0) < 0) return false;
    const bool ok = BCryptHashData(hash,reinterpret_cast<UCHAR*>(&m),offsetof(Message, tag),0) >= 0 &&
                    BCryptFinishHash(hash,digest.data(),digest.size(),0) >= 0;
    BCryptDestroyHash(hash);
    return ok;
}
bool valid_pose(float f) { return std::isfinite(f) && std::abs(f) < 1.e6f; }
bool random_nonce(std::uint64_t& nonce) {
    return BCryptGenRandom(nullptr, reinterpret_cast<UCHAR*>(&nonce), sizeof(nonce),
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0 && nonce != 0;
}
}

void Link::forget_peer() {
    peer_nonce_ = received_ = last_heard_ = 0;
    peer_address_ = config_.mode == Mode::Guest ? config_.address : 0;
    peer_port_ = config_.mode == Mode::Guest ? htons(config_.port) : 0;
    remote_ = {};
    connected_ = false;
}
void Link::close() {
    if (socket_ != INVALID_SOCKET) {
        closesocket(socket_);
        WSACleanup();
    }
    if (algorithm_) BCryptCloseAlgorithmProvider(algorithm_,0);
    algorithm_ = nullptr;
    socket_ = INVALID_SOCKET;
    SecureZeroMemory(config_.key.data(), config_.key.size());
    config_ = {};
    nonce_ = sequence_ = next_send_ = 0;
    forget_peer();
}
bool Link::open(const LinkConfig& config) {
    close();
    if (config.mode == Mode::Local || !config.address || config.address == INADDR_BROADCAST ||
        (config.mode == Mode::Guest && !config.port) ||
        std::all_of(config.key.begin(), config.key.end(), [](auto b){ return b == 0; })) return false;
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2,2), &data)) return false;
    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_ == INVALID_SOCKET) { WSACleanup(); return false; }
    config_ = config;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    if (config.mode == Mode::Host) { addr.sin_addr.s_addr = config.address; addr.sin_port = htons(config.port); }
    u_long nonblocking = 1;
    BOOL exclusive = TRUE;
    if (setsockopt(socket_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&exclusive), sizeof(exclusive)) ||
        bind(socket_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) ||
        ioctlsocket(socket_, FIONBIO, &nonblocking) ||
        BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0 ||
        !random_nonce(nonce_)) { close(); return false; }
    forget_peer();
    return true;
}
std::uint16_t Link::bound_port() const {
    sockaddr_in addr{};
    int size = sizeof(addr);
    return getsockname(socket_, reinterpret_cast<sockaddr*>(&addr), &size) ? 0 : ntohs(addr.sin_port);
}
void Link::tick(std::uint64_t now, const PeerState& local) {
    if (socket_ == INVALID_SOCKET) return;
    if (peer_nonce_ && now - last_heard_ >= Timeout) {
        forget_peer();
        if (!random_nonce(nonce_)) { close(); return; }
    }
    // Bound receive work even with unexpected traffic on the chosen interface.
    for (unsigned i=0; i<8; ++i) {
        Message m{};
        sockaddr_in from{};
        int length = sizeof(from);
        int n = recvfrom(socket_, reinterpret_cast<char*>(&m), sizeof(m), 0,
                         reinterpret_cast<sockaddr*>(&from), &length);
        if (n == SOCKET_ERROR) break;
        if (n != sizeof(m) || from.sin_family != AF_INET ||
            (peer_port_ && (from.sin_port != peer_port_ || from.sin_addr.s_addr != peer_address_)) ||
            m.version != Version || m.reserved || m.padding || (m.flags & ~7) || m.character > 1 ||
            ((m.flags & 6) && !(m.flags & 1)) || !m.sender || m.sender == nonce_ || !m.sequence ||
            (m.recipient && m.recipient != nonce_) ||
            (config_.mode == Mode::Guest && !m.recipient) || (connected_ && !m.recipient) ||
            (peer_nonce_ && (m.sender != peer_nonce_ || m.sequence <= received_)) ||
            !valid_pose(m.x) || !valid_pose(m.y) || !valid_pose(m.z)) continue;
        std::array<UCHAR,32> expected{};
        if (!sign(algorithm_, config_.key, m, expected)) continue;
        unsigned difference = 0;
        for (unsigned j=0; j<expected.size(); ++j) difference |= expected[j] ^ m.tag[j];
        if (difference) continue;
        peer_address_ = from.sin_addr.s_addr;
        peer_port_ = from.sin_port;
        peer_nonce_ = m.sender;
        last_heard_ = now;
        received_ = m.sequence;
        if (m.recipient == nonce_) {
            connected_ = true;
            remote_ = {bool(m.flags & 1), bool(m.flags & 2), static_cast<Character>(m.character),
                       {m.x,m.y,m.z,bool(m.flags & 4)}};
        }
    }
    if (!peer_port_ || now < next_send_) return;
    next_send_ = now+100;
    Message m{};
    m.version = Version;
    m.sender = nonce_; m.recipient = peer_nonce_; m.sequence = ++sequence_;
    if (peer_nonce_ && local.joined) {
        m.flags = 1 | (local.ready ? 2 : 0);
        m.character = static_cast<std::uint8_t>(local.character);
        if (local.pose.present && valid_pose(local.pose.x) && valid_pose(local.pose.y) && valid_pose(local.pose.z)) {
            m.flags |= 4;
            m.x = local.pose.x; m.y = local.pose.y; m.z = local.pose.z;
        }
    }
    sockaddr_in dest{};
    dest.sin_family = AF_INET; dest.sin_addr.s_addr = peer_address_; dest.sin_port = peer_port_;
    if (sign(algorithm_, config_.key, m, m.tag))
        sendto(socket_, reinterpret_cast<const char*>(&m), sizeof(m), 0,
               reinterpret_cast<sockaddr*>(&dest), sizeof(dest));
}
} // namespace coop
