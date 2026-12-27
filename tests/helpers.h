#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "game.h"

// Returns the given numbers in order, so a test decides every roll.
class ScriptedRandom final : public florin::Random {
public:
    explicit ScriptedRandom(std::vector<int> values) : values_(std::move(values)) {}
    int between(int low, int high) override {
        if (next_ >= values_.size()) {
            throw std::out_of_range("The test script has no more numbers.");
        }
        const int value = values_[next_++];
        if (value < low || value > high) {
            throw std::out_of_range("The test script has a number outside the range.");
        }
        return value;
    }

private:
    std::vector<int> values_;
    std::size_t next_ = 0;
};

// 28 squares: rest squares every seventh square, all others Luxury.
inline florin::Board luxuryBoard() {
    florin::Board board;
    for (int i = 0; i < 28; ++i) {
        const auto type = i == 0       ? florin::SquareType::Start
                          : i % 7 == 0 ? florin::SquareType::Rest
                                       : florin::SquareType::Luxury;
        board.push_back(florin::makeSquare(type, "S" + std::to_string(i)));
    }
    return board;
}

inline void own(florin::Board& board, std::size_t square, int player, int level) {
    board[square].owner = player;
    board[square].level = level;
}

// Human players A, B, C... who play in that order, followed by the given rolls.
inline florin::Game makeGame(int players, florin::Board board, std::vector<int> rolls, int cash = 100,
                             int rounds = 50) {
    florin::GameConfig config;
    config.startingCash = cash;
    config.maxRounds = rounds;
    config.seatBonus = 0;
    std::vector<int> script;
    for (int i = 0; i < players; ++i) {
        config.players.push_back({std::string(1, static_cast<char>('A' + i)), true});
        script.push_back(6 - i);
        script.push_back(6);
    }
    script.insert(script.end(), rolls.begin(), rolls.end());
    return florin::Game(config, std::move(board), std::make_unique<ScriptedRandom>(std::move(script)));
}

// The Standard board with the standard rules, for human players A, B, C...
inline florin::Game makeStandardGame(int players, florin::Board board, std::vector<int> rolls, int cash = 1500,
                                     int houses = 32, int hotels = 12) {
    florin::GameConfig config;
    config.startingCash = cash;
    config.startBonus = 200;
    config.seatBonus = 0;
    config.buildOnLanding = false;
    config.houses = houses;
    config.hotels = hotels;
    std::vector<int> script;
    for (int i = 0; i < players; ++i) {
        config.players.push_back({std::string(1, static_cast<char>('A' + i)), true});
        script.push_back(6 - i);
        script.push_back(6);
    }
    script.insert(script.end(), rolls.begin(), rolls.end());
    return florin::Game(config, std::move(board), std::make_unique<ScriptedRandom>(std::move(script)));
}

// Two or more human players with auctions, trades, prison, doubles and cards. After the turn order, a card draw uses
// one number: while a deck is complete, it is the index of the card.
inline florin::Game makeFullGame(int players, florin::Board board, std::vector<int> rolls, int cash = 1500,
                                 bool mortgages = false, int houses = 32) {
    florin::GameConfig config;
    config.startingCash = cash;
    config.startBonus = 200;
    config.seatBonus = 0;
    config.buildOnLanding = false;
    config.auctions = true;
    config.trading = true;
    config.prison = true;
    config.mortgages = mortgages;
    config.houses = houses;
    std::vector<int> script;
    for (int i = 0; i < players; ++i) {
        config.players.push_back({std::string(1, static_cast<char>('A' + i)), true});
        script.push_back(6 - i);
        script.push_back(6);
    }
    script.insert(script.end(), rolls.begin(), rolls.end());
    return florin::Game(config, std::move(board), std::make_unique<ScriptedRandom>(std::move(script)));
}

inline int countEvents(const florin::Game& game, florin::EventType type) {
    return static_cast<int>(std::count_if(game.events().begin(), game.events().end(),
                                          [type](const florin::Event& e) { return e.type == type; }));
}
