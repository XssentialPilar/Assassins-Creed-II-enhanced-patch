#pragma once

#include <array>
#include <cstdint>

namespace coop {

enum class Character : std::uint8_t { Ezio, Assassin };
enum class Action { Join, Select, Ready, Leave };
constexpr std::uint32_t Keyboard = 0xffffffffu;

struct Seat {
    std::uint32_t device{};
    Character character{};
    bool ready{};
};

class Seats {
public:
    explicit Seats(unsigned capacity = 2) : capacity_(capacity == 1 ? 1 : 2) {}
    void input(std::uint32_t device, Action action);
    const Seat& operator[](unsigned index) const { return seats_[index]; }
private:
    unsigned capacity_;
    std::array<Seat, 2> seats_{};
};

struct Pose {
    float x{}, y{}, z{};
    bool present{};
};

// Samples the native player only. Missing or changing objects produce an absent pose.
class PlayerReader {
public:
    void initialize(std::uintptr_t image, unsigned code_rva, unsigned code_size, unsigned image_size);
    Pose sample() const;
    bool supported() const { return root_ != 0; }
private:
    std::uintptr_t image_{}, root_{};
};

} // namespace coop
