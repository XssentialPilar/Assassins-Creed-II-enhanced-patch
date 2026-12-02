#include "coop_session.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace coop {

void Seats::input(std::uint32_t device, Action action) {
    if (!device) return;
    for (unsigned i = 0; i < capacity_; ++i) {
        auto& seat = seats_[i];
        if (seat.device != device) continue;
        if (action == Action::Leave) seat = {};
        if (action == Action::Ready) seat.ready = !seat.ready;
        if (action == Action::Select) {
            seat.character = seat.character == Character::Ezio ? Character::Assassin : Character::Ezio;
            seat.ready = false;
        }
        return;
    }
    if (action != Action::Join) return;
    for (unsigned i = 0; i < capacity_; ++i) {
        if (seats_[i].device) continue;
        seats_[i] = {device, i ? Character::Assassin : Character::Ezio, false};
        return;
    }
}

namespace {
template <typename T> bool read(std::uintptr_t address, T& value) {
    SIZE_T copied{};
    return address >= 0x10000 && address <= UINTPTR_MAX - sizeof(T) &&
        ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                          &value, sizeof(value), &copied) && copied == sizeof(value);
}
}

void PlayerReader::initialize(std::uintptr_t image, unsigned code_rva, unsigned code_size, unsigned image_size) {
    *this = {};
    DWORD version{};
    if (image_size != 0x2190000 || code_rva != 0x1000 || code_size != 0x18a4000 ||
        !read(image + 0x14a55, version) || version != image + 0x18a6fc8) return;
    // AC2AP documents the local-player root load. Restrict it to a single absolute
    // operand in this build's data section. Read buffers overlap at chunk boundaries.
    constexpr std::array<BYTE, 5> tail{0x8a,0x41,0x2c,0x84,0xc0};
    constexpr unsigned stride = 65536;
    std::array<BYTE, stride + 10> buf;
    std::uintptr_t candidate{};
    for (unsigned at = 0; at < code_size; at += stride) {
        const auto bytes = std::min<unsigned>(buf.size(), code_size - at);
        SIZE_T got{};
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(image+code_rva+at),
                               buf.data(), bytes, &got) || got != bytes) return;
        for (auto p = buf.begin()+6; p + 4 < buf.begin()+bytes; ++p) {
            if (*p != tail[0] || p[-6] != 0x8b || (p[-5] & 0xc7) != 0x05 ||
                !std::equal(tail.begin(), tail.end(), p)) continue;
            DWORD address{};
            std::memcpy(&address, &p[-4], sizeof(address));
            if (address < image+0x1c6b000 || address > image+0x1e67354) continue;
            if (candidate && candidate != address) return;
            candidate = address;
        }
    }
    image_ = image;
    root_ = candidate;
}

Pose PlayerReader::sample() const {
    std::uintptr_t manager{}, local{}, handle{}, behavior{}, entity{}, world{}, type{}, again{};
    if (!root_ || !read(root_, manager) || !read(manager+0x20, local) ||
        !read(local+0x18, handle) || !read(handle, behavior) ||
        !read(behavior, type) || type != image_+0x1a07898 ||
        !read(behavior+8, entity) || !read(entity, type) || type != image_+0x18b3720 ||
        !read(entity+0x6c, world) || !read(world, type) || type != image_+0x18ab51c) return {};
    std::array<float, 3> xyz{};
    if (!read(entity+0x40, xyz) || !read(handle, again) || again != behavior ||
        !read(entity+0x6c, again) || again != world ||
        !std::all_of(xyz.begin(), xyz.end(), [](float n){ return std::isfinite(n) && std::abs(n) < 1.e6f; })) return {};
    return {xyz[0], xyz[1], xyz[2], true};
}
} // namespace coop
