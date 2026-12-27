#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "board.h"
#include "random.h"

namespace florin {

// How a computer player spends. It buys or builds when at least `reserve`
// florins are left afterwards, and then only `chance` percent of the time.
struct CpuStyle {
    int reserve = 30;
    int chance = 100;
};

struct PlayerSetup {
    std::string name;
    bool human = false;
    CpuStyle style{};
};

struct GameConfig {
    static constexpr int minRounds = 2;
    static constexpr int maxRoundsAllowed = 1000;

    std::vector<PlayerSetup> players;
    int maxRounds = 50;
    int startingCash = 100;
    int startBonus = 20;  // paid when passing or landing on the start
    // Quick: build by landing on your own property again. Otherwise the standard
    // rules apply: own the whole group, build evenly, and only before rolling.
    bool buildOnLanding = true;
    int houses = 32;  // buildings the bank has, with the standard rules
    int hotels = 12;
    int seatBonus = 20;   // extra starting cash for each place later in the turn order
};

struct Player {
    std::string name;
    bool human = false;
    int cash = 0;
    int position = 0;
    bool bankrupt = false;
};

struct Dice {
    int first = 0;
    int second = 0;
    int total() const { return first + second; }
};

enum class EventType {
    OrderRoll,
    OrderTie,
    SeatBonus,
    RoundStarted,
    Moved,
    StartBonus,
    RentPaid,
    TaxPaid,
    Bought,
    Built,
    Declined,
    CannotAfford,
    NothingToDo,
    Bankrupt,
    LastStanding,
    RoundLimit,
    Winner
};

struct Event {
    EventType type;
    int player = -1;
    int square = -1;
    int amount = 0;  // money moved, or the round number
    int due = 0;     // money owed, for a bankruptcy
    int other = -1;  // the player who receives the money, or -1 for the bank
    bool hotel = false;
    Dice dice{};
};

enum class Phase { AwaitRoll, AwaitBuy, AwaitBuild, Over };

// The rules of the game. It shows nothing and asks nothing: callers look at
// phase(), make a move, and read the events that were added.
class Game {
public:
    Game(GameConfig config, Board board, std::unique_ptr<Random> random);

    // Moves. Each throws std::logic_error if it is not allowed right now.
    void roll();
    void decide(bool accept);
    void build(int square);  // standard rules, before rolling
    void playCpuTurn();

    Phase phase() const { return phase_; }
    int round() const { return round_; }
    int maxRounds() const { return config_.maxRounds; }
    int currentPlayer() const { return order_[turn_]; }
    Dice lastDice() const { return lastDice_; }
    const std::vector<Player>& players() const { return players_; }
    const std::vector<int>& turnOrder() const { return order_; }
    const Board& board() const { return board_; }
    const std::vector<Event>& events() const { return events_; }
    // Filled when the game is over; several players can share the win.
    const std::vector<int>& winners() const { return winners_; }
    // Price of the decision being waited for, or 0.
    int decisionPrice() const;
    // Cash plus everything paid for the properties and buildings still owned.
    int score(int player) const;
    bool ownsGroup(int player, int group) const;
    // Rent for a square right now. For a utility, the dice are multiplied by this.
    int rent(int square) const;
    // Squares where the current player may build before rolling.
    std::vector<int> buildable() const;
    int housesLeft() const;
    int hotelsLeft() const;

private:
    Player& at(int player) { return players_[static_cast<std::size_t>(player)]; }
    const Player& at(int player) const { return players_[static_cast<std::size_t>(player)]; }
    Square& currentSquare();
    const Square& currentSquare() const;

    Dice rollDice();
    std::vector<int> rollForOrder(const std::vector<int>& group);
    void resolveSquare();
    void payRent(const Square& square);
    void pay(int due, int creditor);
    void goBankrupt(int creditor, int due);
    void offer(int price, Phase next);
    void finishTurn();
    int groupCount(int player, int group) const;
    bool cpuCanSpend(int price);
    void cpuBuild();
    int activePlayers() const;
    void finishGame(EventType reason);
    void add(Event event) { events_.push_back(event); }

    GameConfig config_;
    Board board_;
    std::unique_ptr<Random> random_;
    std::vector<Player> players_;
    std::vector<int> order_;
    std::size_t turn_ = 0;
    int round_ = 1;
    Phase phase_ = Phase::AwaitRoll;
    Dice lastDice_{};
    std::vector<int> winners_;
    std::vector<Event> events_;
};

}  // namespace florin
