#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "game.h"
#include "logger.h"

namespace florin {

enum class Mode { Quick, Standard };
enum class Level { Easy, Normal, Hard };

std::string onOff(bool on);
std::optional<bool> isOn(const std::string& text);
std::string name(Mode mode);
std::string name(Level level);
std::optional<Mode> modeNamed(const std::string& text);
std::optional<Level> levelNamed(const std::string& text);

struct GameSettings {
    static constexpr int minPlayers = 2;
    static constexpr int maxPlayers = 6;
    static constexpr std::size_t maxNameLength = 16;
    static constexpr int minCash = 10;
    static constexpr int maxCash = 10000;

    Mode mode = Mode::Quick;
    std::vector<std::string> people{"You"};  // empty names are filled in
    int players = 4;                         // people and computers
    int rounds = 50;
    Level level = Level::Normal;
    // House rules. Empty means the usual rule of the board.
    std::optional<int> startingCash{};
    std::optional<bool> auctions{};
    bool doubleStart = false;
    std::optional<bool> trading{};  // this and the pot only on the Standard board
    bool pot = false;
};

// Throws std::invalid_argument if a setting is not allowed.
GameConfig makeConfig(const GameSettings& settings);
CpuStyle cpuStyle(Mode mode, Level level);
Board makeBoard(Mode mode, Random& random);

// A game is saved as its settings, its code and its moves. Loading plays the moves
// again, so a changed file cannot lead to a position that the rules do not allow.
struct SavedGame {
    GameSettings settings;
    std::uint32_t seed = 0;
    std::vector<std::string> moves;
    std::uint64_t fingerprint = 0;  // of the whole history, to notice a difference
    long long savedAt = 0;          // seconds since 1970
    int round = 1;                  // only shown in the list
};

// The one game being played, and its log. Not thread-safe: the server locks it.
class Session {
public:
    explicit Session(Logger logger) : logger_(std::move(logger)) {}

    void start(const GameSettings& settings, std::uint32_t seed);
    const Game& game() const { return *game_; }
    // Changes after every move, so an outdated click can be recognised.
    long version() const { return version_; }

    void play(const std::string& move);  // see moves.h
    SavedGame save() const;
    // Throws std::runtime_error, and keeps the current game, if the saved one cannot be repeated.
    void load(const SavedGame& saved);
    std::string json() const;

private:
    Logger logger_;
    std::unique_ptr<Game> game_;
    void begin(std::unique_ptr<Game> game, const GameSettings& settings, std::uint32_t seed);

    std::uint32_t seed_ = 0;
    GameSettings settings_;
    std::vector<std::string> moves_;
    long version_ = 0;
};

}  // namespace florin
