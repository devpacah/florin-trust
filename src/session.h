#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "game.h"
#include "logger.h"

namespace florin {

struct QuickSettings {
    static constexpr int minPlayers = 2;
    static constexpr int maxPlayers = 6;
    static constexpr std::size_t maxNameLength = 16;

    bool withHuman = true;
    std::string name = "You";
    int players = 4;  // including the human
    int rounds = 50;
};

// Throws std::invalid_argument if a setting is not allowed.
GameConfig quickConfig(const QuickSettings& settings);

// The one game being played, and its log. Not thread-safe: the server locks it.
class Session {
public:
    explicit Session(Logger logger) : logger_(std::move(logger)) {}

    void start(const GameConfig& config, std::uint32_t seed);
    bool started() const { return game_ != nullptr; }
    const Game& game() const { return *game_; }
    // Changes after every move, so an outdated click can be recognised.
    long version() const { return version_; }

    void apply(const std::function<void(Game&)>& move);
    std::string json() const;

private:
    Logger logger_;
    std::unique_ptr<Game> game_;
    std::uint32_t seed_ = 0;
    long version_ = 0;
};

}  // namespace florin
