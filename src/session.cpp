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
    if (length > GameSettings::maxNameLength) {
        throw std::invalid_argument("The name can have at most 16 characters.");
    }
    return name;
}

}  // namespace

CpuStyle cpuStyle(Mode mode, Level level) {
    const bool quick = mode == Mode::Quick;
    switch (level) {
        case Level::Easy: return {0, 25};
        case Level::Normal: return {quick ? 30 : 100, 60};
        case Level::Hard: return {quick ? 30 : 400, 100};
    }
    return {};
}

Board makeBoard(Mode mode, Random& random) {
    return mode == Mode::Quick ? makeQuickBoard(random) : makeStandardBoard();
}

GameConfig makeConfig(const GameSettings& settings) {
    if (settings.players < GameSettings::minPlayers || settings.players > GameSettings::maxPlayers) {
        throw std::invalid_argument("The number of players must be between 2 and 6.");
    }
    GameConfig config;
    config.maxRounds = settings.rounds;
    if (settings.mode == Mode::Standard) {
        config.startingCash = 1500;
        config.startBonus = 200;
        config.seatBonus = 0;
        config.buildOnLanding = false;
        config.auctions = true;
        config.trading = true;
        config.prison = true;
    }
    if (settings.withHuman) {
        config.players.push_back({checkedName(settings.name), true});
    }
    for (int i = 1; static_cast<int>(config.players.size()) < settings.players; ++i) {
        config.players.push_back({"CPU " + std::to_string(i), false, cpuStyle(settings.mode, settings.level)});
    }
    return config;
}

void Session::start(const GameSettings& settings, std::uint32_t seed) {
    const GameConfig config = makeConfig(settings);
    auto random = std::make_unique<SeededRandom>(seed);
    Board board = makeBoard(settings.mode, *random);
    game_ = std::make_unique<Game>(config, std::move(board), std::move(random));
    seed_ = seed;
    mode_ = settings.mode;
    ++version_;
    logger_.startGame(std::string(mode_ == Mode::Quick ? "Quick" : "Standard") + " game, " + std::to_string(config.maxRounds) + " rounds, game code " + std::to_string(seed));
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
    return game_ ? gameToJson(*game_, version_, seed_, mode_ == Mode::Quick ? "quick" : "standard") : std::string("{\"phase\":\"none\"}");
}

}  // namespace florin
