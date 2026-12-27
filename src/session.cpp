#include "session.h"

#include <cstdint>
#include <ctime>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

#include "event_text.h"
#include "json.h"
#include "moves.h"

namespace florin {

namespace {

// Removes spaces at both ends and checks the length in characters, not bytes.
std::string checkedName(const std::string& text, const std::string& ifEmpty) {
    const std::size_t first = text.find_first_not_of(' ');
    if (first == std::string::npos) {
        return ifEmpty;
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

std::unique_ptr<Game> newGame(const GameSettings& settings, std::uint32_t seed) {
    const GameConfig config = makeConfig(settings);
    auto random = std::make_unique<SeededRandom>(seed);
    Board board = makeBoard(settings.mode, *random);
    return std::make_unique<Game>(config, std::move(board), std::move(random));
}

// FNV-1a over the text of every event. It changes if anything went differently.
std::uint64_t fingerprint(const Game& game) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const Event& event : game.events()) {
        for (char c : describe(game, event)) {
            hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
        }
    }
    return hash;
}

}  // namespace

std::string onOff(bool on) { return on ? "on" : "off"; }

std::optional<bool> isOn(const std::string& text) {
    return text == "on" ? std::optional<bool>(true) : text == "off" ? std::optional<bool>(false) : std::nullopt;
}

std::string name(Mode mode) { return mode == Mode::Quick ? "quick" : "standard"; }

std::string name(Level level) { return level == Level::Easy ? "easy" : level == Level::Normal ? "normal" : "hard"; }

std::optional<Mode> modeNamed(const std::string& text) {
    for (const Mode mode : {Mode::Quick, Mode::Standard}) {
        if (name(mode) == text) {
            return mode;
        }
    }
    return std::nullopt;
}

std::optional<Level> levelNamed(const std::string& text) {
    for (const Level level : {Level::Easy, Level::Normal, Level::Hard}) {
        if (name(level) == text) {
            return level;
        }
    }
    return std::nullopt;
}

CpuStyle cpuStyle(Mode mode, Level level) {
    const bool quick = mode == Mode::Quick;
    const int reserve = quick ? 30 : 100;
    switch (level) {
        case Level::Easy: return {0, 25};
        case Level::Normal: return {reserve, quick ? 60 : 50};
        case Level::Hard: return {reserve, 100};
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
        config.mortgages = true;
    } else {
        config.bidStep = 1;  // its prices are small
    }
    if (settings.startingCash) {
        if (*settings.startingCash < GameSettings::minCash || *settings.startingCash > GameSettings::maxCash) {
            throw std::invalid_argument("The starting money must be between 10 and 10000 florins.");
        }
        config.startingCash = *settings.startingCash;
        if (settings.mode == Mode::Quick) {
            config.seatBonus = config.startingCash / 5;  // a fixed bonus would decide games with little money
        }
    }
    config.auctions = settings.auctions.value_or(config.auctions);
    config.doubleStart = settings.doubleStart;
    if (settings.mode == Mode::Quick && (settings.pot || settings.trading.value_or(false))) {
        throw std::invalid_argument("Trading and the pot need the Standard board.");
    }
    config.trading = settings.trading.value_or(config.trading);
    config.pot = settings.pot;
    const std::size_t people = settings.people.size();
    if (people > static_cast<std::size_t>(settings.players)) {
        throw std::invalid_argument("There are more people than players.");
    }
    for (std::size_t i = 0; i < people; ++i) {
        const std::string number = std::to_string(i + 1);
        config.players.push_back({checkedName(settings.people[i], people == 1 ? "You" : "Player " + number), true});
    }
    for (int i = 1; static_cast<int>(config.players.size()) < settings.players; ++i) {
        config.players.push_back({"CPU " + std::to_string(i), false, cpuStyle(settings.mode, settings.level)});
    }
    std::set<std::string> names;
    for (const PlayerSetup& player : config.players) {
        if (!names.insert(player.name).second) {
            throw std::invalid_argument("Two players have the same name: " + player.name + ".");
        }
    }
    return config;
}

void Session::begin(std::unique_ptr<Game> game, const GameSettings& settings, std::uint32_t seed) {
    game_ = std::move(game);
    settings_ = settings;
    seed_ = seed;
    moves_.clear();
    ++version_;
    logger_.startGame(std::string(settings.mode == Mode::Quick ? "Quick" : "Standard") + " game, " +
                      std::to_string(settings.rounds) + " rounds, " + std::to_string(game_->config().startingCash) +
                      " florins to start, auctions " + onOff(game_->config().auctions) + ", trading " +
                      onOff(game_->config().trading) + ", double start " + onOff(game_->config().doubleStart) +
                      ", pot " + onOff(game_->config().pot) + ", game code " + std::to_string(seed));
    logger_.write(*game_);
}

void Session::start(const GameSettings& settings, std::uint32_t seed) {
    begin(newGame(settings, seed), settings, seed);
}

void Session::play(const std::string& move) {
    if (!game_) {
        throw std::logic_error("No game has been started.");
    }
    applyMove(*game_, move);
    moves_.push_back(move);
    ++version_;
    logger_.write(*game_);
}

SavedGame Session::save() const {
    if (!game_ || game_->phase() == Phase::Over) {
        throw std::runtime_error("There is no game to save.");
    }
    return {settings_, seed_, moves_, fingerprint(*game_), static_cast<long long>(std::time(nullptr)), game_->round()};
}

void Session::load(const SavedGame& saved) {
    std::unique_ptr<Game> game;
    try {
        game = newGame(saved.settings, saved.seed);
        for (const std::string& move : saved.moves) {
            applyMove(*game, move);
        }
    } catch (const std::logic_error&) {
        game.reset();
    }
    if (!game || fingerprint(*game) != saved.fingerprint) {
        throw std::runtime_error("This saved game is damaged or comes from another version of Florin Trust.");
    }
    begin(std::move(game), saved.settings, saved.seed);
    moves_ = saved.moves;
}

std::string Session::json() const {
    return game_ ? gameToJson(*game_, version_, seed_, name(settings_.mode)) : std::string("{\"phase\":\"none\"}");
}

}  // namespace florin
