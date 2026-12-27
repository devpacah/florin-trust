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
    int startBonus = 5;  // paid when passing or landing on the start
    // Quick: build by landing on your own property again. Otherwise the standard
    // rules apply: own the whole group, build evenly, and only before rolling.
    bool buildOnLanding = true;
    int houses = 32;  // buildings the bank has, with the standard rules
    int hotels = 12;
    bool auctions = false;  // a property that is not bought goes to the highest bidder
    int bidStep = 10;       // how much higher each bid must be
    bool trading = false;
    bool doubleStart = false;  // landing exactly on the start pays twice
    bool pot = false;          // what players pay the bank waits for whoever lands on a rest square
    // Also selling buildings, and a bankrupt player's property goes to the creditor.
    bool mortgages = false;
    bool prison = false;  // also extra rolls for doubles, and cards
    int seatBonus = 20;   // extra starting cash for each place later in the turn order
};

struct Player {
    std::string name;
    bool human = false;
    int cash = 0;
    int position = 0;
    bool bankrupt = false;
    int prisonTurn = 0;              // 1 to 3 while in prison, otherwise 0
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
    int giveCards = 0;  // prison cards
    int takeCards = 0;
};

struct Debt {
    int amount = 0;
    int creditor = -1;  // -1 for the bank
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
    PotCollected,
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
    Received,   // from the bank, or from `other`
    Paid,       // to `other`
    MustRaise,  // sell or mortgage to pay `amount`
    Mortgaged,
    Redeemed,
    SoldBuilding,
    SoldEverything,  // all buildings, in a bankruptcy
    TookOver,        // `amount` properties of `other`
    NoRent,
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

enum class Phase { AwaitRoll, AwaitBuy, AwaitBuild, AwaitBid, AwaitTrade, AwaitPayment, Over };

// The rules of the game. It shows nothing and asks nothing: callers look at
// phase(), make a move, and read the events that were added.
class Game {
public:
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
    // Before rolling, or while a debt waits. The debt is paid as soon as there is
    // enough money.
    void mortgage(int square);
    void sellBuilding(int square);
    void redeem(int square);  // before rolling
    void raiseMoney();        // chooses what to sell and mortgage for the player
    void playCpuTurn();

    Phase phase() const { return phase_; }
    int round() const { return round_; }
    int maxRounds() const { return config_.maxRounds; }
    int currentPlayer() const { return order_[turn_]; }
    const GameConfig& config() const { return config_; }
    // The player who must act now. Differs from the current player in auctions and trades.
    int actor() const;
    const Auction& auction() const { return auction_; }
    int minimumBid() const { return auction_.bid + config_.bidStep; }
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
    // The score of every player at the start of each round, and at the end.
    const std::vector<std::vector<int>>& totals() const { return totals_; }
    // Price of the decision being waited for, or 0.
    int decisionPrice() const;
    // Cash plus the price of the properties and buildings still owned.
    int score(int player) const;
    bool ownsGroup(int player, int group) const;
    // Rent for a square right now. For a utility, the dice are multiplied by this.
    int rent(int square) const;
    // Squares where the current player may build before rolling.
    std::vector<int> buildable() const;
    std::vector<int> mortgageable() const;
    std::vector<int> sellable() const;
    std::vector<int> redeemable() const;
    // What selling a building there brings.
    int salePrice(int square) const;
    // The debt that waits for money.
    Debt debt() const { return phase_ == Phase::AwaitPayment ? debts_.front().debt : Debt{}; }
    int pot() const { return pot_; }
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
    struct Bill {
        Debt debt;
        EventType type = EventType::Paid;
    };
    enum class Then { FinishTurn, MoveByDice };
    void owe(std::vector<Bill> bills, Then then = Then::FinishTurn);
    void settle();
    void payBank(int amount);
    int raisable() const;
    int highestLevel(int group) const;
    bool groupMortgaged(int group) const;
    void moveByDice();
    void arrest();
    void drawCard(int deck);
    void playCard(const Card& card, int deck);
    int nextSquare(SquareType type) const;
    void notBought();
    void startAuction(int square);
    void nextAuction();
    void continueAuction();
    void goBankrupt(int creditor, int due);
    void offer(int price, Phase next);
    void finishTurn();
    int groupCount(int player, int group) const;
    const CpuStyle& style(int player) const;
    bool cpuCanSpend(int price);
    void cpuRedeem();
    void cpuBuild();
    void cpuLeavePrison();
    void cpuBid();
    bool cpuPropose();
    double estate(int player, const std::vector<int>& owners) const;
    double tradeGain(int player, const Trade& trade) const;
    double rivalry() const;
    int activePlayers() const;
    void finishGame(EventType reason);
    void recordTotals();
    void add(Event event) { events_.push_back(std::move(event)); }

    GameConfig config_;
    Board board_;
    std::unique_ptr<Random> random_;
    std::vector<Player> players_;
    std::vector<int> order_;
    std::size_t turn_ = 0;
    int round_ = 1;
    Phase phase_ = Phase::AwaitRoll;
    Dice lastDice_{};
    int pot_ = 0;
    int doubles_ = 0;         // in a row, this turn
    bool extraRoll_ = false;  // the current player rolls again after this move
    std::vector<Bill> debts_;
    Then then_ = Then::FinishTurn;
    Auction auction_{};
    std::vector<int> toAuction_;  // properties of a bankrupt player
    Trade trade_{};
    bool proposed_ = false;                       // a computer proposes once per turn
    std::vector<std::pair<Trade, int>> refused_;  // with the round of the refusal
    std::array<std::vector<int>, 2> decks_;       // cards not drawn yet
    std::vector<int> winners_;
    std::vector<Event> events_;
    std::vector<std::vector<int>> totals_;
};

}  // namespace florin
