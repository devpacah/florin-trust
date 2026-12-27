#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "game.h"
#include "logger.h"

namespace florin {

// Three computer players, plus a human or a fourth computer player.
GameConfig quickConfig(bool withHuman, int rounds);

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
    long version_ = 0;
};

}  // namespace florin
