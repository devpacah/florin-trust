#pragma once

#include <cstdint>
#include <random>

namespace florin {

// Source of all chance in the game. Tests replace it with fixed values.
class Random {
public:
    virtual ~Random() = default;
    // Returns a number from low to high, both included.
    virtual int between(int low, int high) = 0;
};

// The same seed gives the same game on every platform.
class SeededRandom final : public Random {
public:
    explicit SeededRandom(std::uint32_t seed) : engine_(seed) {}
    int between(int low, int high) override;

private:
    std::mt19937 engine_;
};

}  // namespace florin
