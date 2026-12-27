#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "board.h"
#include "cards.h"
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
    bool auctions = false;  // a property that is not bought goes to the highest bidder
    bool trading = false;
    bool prison = false;    // also extra rolls for doubles, and cards
    int seatBonus = 20;   // extra starting cash for each place later in the turn order
};

struct Player {
    std::string name;
    bool human = false;
    int cash = 0;
    int position = 0;
    bool bankrupt = false;
    int prisonTurn = 0;            // 1 to 3 while in prison, otherwise 0
    std::vector<int> prisonCards{};  // the deck of each card kept to leave the prison
};

struct Dice {
    int first = 0;
    int second = 0;
    int total() const { return first + second; }
};

// `from` gives its squares and `cash` for the squares of `to`. Negative cash is
// money that `from` receives.
struct Trade {
    int from = -1;
    int to = -1;
    std::vector<int> give{};
    std::vector<int> take{};
    int cash = 0;
};

struct Auction {
    int square = -1;
    int bid = 0;
    int leader = -1;             // the highest bidder
    std::vector<int> bidders{};  // still taking part; the first one acts next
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
    AuctionStarted,
    Bid,
    AuctionWon,
    AuctionUnsold,
    TradeOffered,
    TradeAccepted,
    TradeRefused,
    ExtraRoll,
    ThirdDouble,
    Arrested,
    StayedInPrison,
    LeftByDouble,
    LeftByCard,
    CardDrawn,
    CardMoved,
    Received,  // from the bank, or from `other`
    Paid,      // to `other`
    Bankrupt,
    LastStanding,
    RoundLimit,
    Winner
};

struct Event {
    EventType type;
    int player = -1;
    int square = -1;
    int amount = 0;  // money moved, the round number, or the number of a card
    int due = 0;     // money owed, for a bankruptcy
    int other = -1;  // the other player, -1 for the bank, or the deck of a card
    bool hotel = false;
    Dice dice{};
    Trade trade{};
};

enum class Phase { AwaitRoll, AwaitBuy, AwaitBuild, AwaitBid, AwaitTrade, Over };

// The rules of the game. It shows nothing and asks nothing: callers look at
// phase(), make a move, and read the events that were added.
class Game {
public:
    static constexpr int bidStep = 10;
    static constexpr int prisonFine = 50;

    Game(GameConfig config, Board board, std::unique_ptr<Random> random);

    // Moves. Each throws std::logic_error if it is not allowed right now.
    void roll();
    void decide(bool accept);
    void build(int square);  // standard rules, before rolling
    void bid(int amount);
    void pass();
    void propose(const Trade& trade);  // current player, before rolling
    void answer(bool accept);
    void leavePrison(bool withCard);  // before rolling; without a card it costs the fine
    void playCpuTurn();

    Phase phase() const { return phase_; }
    int round() const { return round_; }
    int maxRounds() const { return config_.maxRounds; }
    int currentPlayer() const { return order_[turn_]; }
    // The player who must act now. Differs from the current player in auctions and trades.
    int actor() const;
    const Auction& auction() const { return auction_; }
    int minimumBid() const { return auction_.bid + bidStep; }
    const Trade& trade() const { return trade_; }
    bool canTrade() const { return config_.trading && phase_ == Phase::AwaitRoll; }
    // Owned, and without buildings in its group.
    bool tradable(int square) const;
    Dice lastDice() const { return lastDice_; }
    const std::vector<Player>& players() const { return players_; }
    const std::vector<int>& turnOrder() const { return order_; }
    const Board& board() const { return board_; }
    const std::vector<Event>& events() const { return events_; }
    // Filled when the game is over; several players can share the win.
    const std::vector<int>& winners() const { return winners_; }
    // Price of the decision being waited for, or 0.
    int decisionPrice() const;
    // Cash plus the price of the properties and buildings still owned.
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
    // How rent is charged after some cards.
    enum class CardRent { None, DoubleGate, TenTimesDice };
    void moveTo(int square, bool collectAtStart);
    void resolveSquare(CardRent cardRent = CardRent::None);
    void payRent(const Square& square, CardRent cardRent);
    // False if the player could not pay and is bankrupt.
    bool pay(int due, int creditor, EventType type);
    void arrest();
    void drawCard(int deck);
    void playCard(const Card& card, int deck);
    int nextSquare(SquareType type) const;
    void notBought();
    void continueAuction();
    void goBankrupt(int creditor, int due);
    void offer(int price, Phase next);
    void finishTurn();
    int groupCount(int player, int group) const;
    const CpuStyle& style(int player) const;
    bool cpuCanSpend(int price);
    void cpuBuild();
    void cpuLeavePrison();
    void cpuBid();
    bool cpuPropose();
    double estate(int player, const std::vector<int>& owners) const;
    double tradeGain(int player, const Trade& trade) const;
    double rivalry() const;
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
    int doubles_ = 0;         // in a row, this turn
    bool extraRoll_ = false;  // the current player rolls again after this move
    Auction auction_{};
    Trade trade_{};
    bool proposed_ = false;                       // a computer proposes once per turn
    std::vector<std::pair<Trade, int>> refused_;  // with the round of the refusal
    std::array<std::vector<int>, 2> decks_;       // cards not drawn yet
    std::vector<int> winners_;
    std::vector<Event> events_;
};

}  // namespace florin
