#include "session.h"

#include <stdexcept>
#include <utility>

#include "json.h"

namespace florin {

namespace {

// Removes spaces at both ends and checks the length in characters, not bytes.
std::string checkedName(const std::string& text) {
    const std::size_t first = text.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "You";
    }
    const std::string name = text.substr(first, text.find_last_not_of(' ') - first + 1);
    std::size_t length = 0;
    for (char c : name) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7f) {
            throw std::invalid_argument("The name contains a character that is not allowed.");
        }
        length += (byte & 0xC0) != 0x80 ? 1 : 0;
    }
    if (length > QuickSettings::maxNameLength) {
        throw std::invalid_argument("The name can have at most 16 characters.");
    }
    return name;
}

}  // namespace

GameConfig quickConfig(const QuickSettings& settings) {
    if (settings.players < QuickSettings::minPlayers || settings.players > QuickSettings::maxPlayers) {
        throw std::invalid_argument("The number of players must be between 2 and 6.");
    }
    GameConfig config;
    config.maxRounds = settings.rounds;
    if (settings.withHuman) {
        config.players.push_back({checkedName(settings.name), true});
    }
    for (int i = 1; static_cast<int>(config.players.size()) < settings.players; ++i) {
        config.players.push_back({"CPU " + std::to_string(i), false});
    }
    return config;
}

void Session::start(const GameConfig& config, std::uint32_t seed) {
    auto random = std::make_unique<SeededRandom>(seed);
    Board board = makeQuickBoard(*random);
    game_ = std::make_unique<Game>(config, std::move(board), std::move(random));
    seed_ = seed;
    ++version_;
    logger_.startGame("Quick game, " + std::to_string(config.maxRounds) + " rounds, game code " + std::to_string(seed));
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
    return game_ ? gameToJson(*game_, version_, seed_) : std::string("{\"phase\":\"none\"}");
}

}  // namespace florin
