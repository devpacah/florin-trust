#include "session.h"

#include <stdexcept>
#include <utility>

#include "json.h"

namespace florin {

GameConfig quickConfig(bool withHuman, int rounds) {
    GameConfig config;
    config.maxRounds = rounds;
    config.players.push_back(withHuman ? PlayerSetup{"You", true} : PlayerSetup{"CPU 4", false});
    for (int i = 1; i <= 3; ++i) {
        config.players.push_back({"CPU " + std::to_string(i), false});
    }
    return config;
}

void Session::start(const GameConfig& config, std::uint32_t seed) {
    auto random = std::make_unique<SeededRandom>(seed);
    Board board = makeQuickBoard(*random);
    game_ = std::make_unique<Game>(config, std::move(board), std::move(random));
    ++version_;
    logger_.startGame("Quick game, " + std::to_string(config.maxRounds) + " rounds, seed " + std::to_string(seed));
    logger_.write(*game_);
}

void Session::apply(const std::function<void(Game&)>& move) {
    if (!game_) {
        throw std::logic_error("No game has been started.");
    }
    move(*game_);
    ++version_;
    logger_.write(*game_);
}

std::string Session::json() const {
    return game_ ? gameToJson(*game_, version_) : std::string("{\"phase\":\"none\"}");
}

}  // namespace florin
