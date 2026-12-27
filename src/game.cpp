#include "game.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace florin {

Game::Game(GameConfig config, Board board, std::unique_ptr<Random> random)
    : config_(std::move(config)), board_(std::move(board)), random_(std::move(random)) {
    if (config_.players.size() < 2) {
        throw std::invalid_argument("A game needs at least two players.");
    }
    if (config_.maxRounds < GameConfig::minRounds || config_.maxRounds > GameConfig::maxRoundsAllowed) {
        throw std::invalid_argument("The number of rounds must be between 2 and 1000.");
    }
    if (board_.empty() || !random_) {
        throw std::invalid_argument("A game needs a board and a random source.");
    }

    std::vector<int> everyone;
    for (const PlayerSetup& setup : config_.players) {
        everyone.push_back(static_cast<int>(players_.size()));
        players_.push_back({setup.name, setup.human, config_.startingCash});
    }
    order_ = rollForOrder(everyone);
    // Early players claim squares first, so later ones start with more cash.
    for (std::size_t seat = 1; seat < order_.size() && config_.seatBonus > 0; ++seat) {
        const int bonus = config_.seatBonus * static_cast<int>(seat);
        at(order_[seat]).cash += bonus;
        add({EventType::SeatBonus, order_[seat], -1, bonus});
    }
    add({EventType::RoundStarted, -1, -1, round_});
    recordTotals();
}

Dice Game::rollDice() {
    Dice dice;
    dice.first = random_->between(1, 6);
    dice.second = random_->between(1, 6);
    return dice;
}

// Highest roll first. Tied players roll again among themselves only.
std::vector<int> Game::rollForOrder(const std::vector<int>& group) {
    std::vector<std::pair<int, int>> rolls;  // total, player
    for (int player : group) {
        const Dice dice = rollDice();
        rolls.emplace_back(dice.total(), player);
        Event event{EventType::OrderRoll, player};
        event.dice = dice;
        add(event);
    }
    std::stable_sort(rolls.begin(), rolls.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

    std::vector<int> result;
    for (auto first = rolls.begin(); first != rolls.end();) {
        const auto last =
            std::find_if(first, rolls.end(), [first](const auto& roll) { return roll.first != first->first; });
        std::vector<int> tied;
        for (auto it = first; it != last; ++it) {
            tied.push_back(it->second);
        }
        if (tied.size() > 1) {
            add({EventType::OrderTie, -1, -1, static_cast<int>(tied.size())});
            tied = rollForOrder(tied);
        }
        result.insert(result.end(), tied.begin(), tied.end());
        first = last;
    }
    return result;
}

Square& Game::currentSquare() { return board_[static_cast<std::size_t>(at(currentPlayer()).position)]; }

const Square& Game::currentSquare() const { return board_[static_cast<std::size_t>(at(currentPlayer()).position)]; }

int Game::actor() const {
    if (phase_ == Phase::AwaitBid) {
        return auction_.bidders.front();
    }
    return phase_ == Phase::AwaitTrade ? trade_.to : currentPlayer();
}

void Game::roll() {
    if (phase_ != Phase::AwaitRoll) {
        throw std::logic_error("It is not time to roll the dice.");
    }
    const int id = currentPlayer();
    Player& player = at(id);
    lastDice_ = rollDice();
    const bool isDouble = config_.prison && lastDice_.first == lastDice_.second;

    const auto addRoll = [this, id, &player](EventType type) {
        Event event{type, id, player.position};
        event.dice = lastDice_;
        add(event);
    };
    if (player.prisonTurn > 0) {
        if (isDouble) {
            player.prisonTurn = 0;  // no extra roll for this double
            addRoll(EventType::LeftByDouble);
        } else {
            addRoll(EventType::StayedInPrison);
            if (player.prisonTurn < 3) {
                ++player.prisonTurn;
                finishTurn();
                return;
            }
            owe({{{prisonFine, -1}, EventType::Paid}}, Then::MoveByDice);
            return;
        }
    } else if (isDouble) {
        if (++doubles_ == 3) {
            addRoll(EventType::ThirdDouble);
            arrest();
            finishTurn();
            return;
        }
        extraRoll_ = true;
    }
    moveByDice();
}

void Game::moveByDice() {
    const int id = currentPlayer();
    Player& player = at(id);
    player.prisonTurn = 0;
    const int size = static_cast<int>(board_.size());
    const int target = player.position + lastDice_.total();
    Event moved{EventType::Moved, id, target % size};
    moved.dice = lastDice_;
    add(moved);
    moveTo(target % size, true);
    resolveSquare();
}

// A lower square number means that the player passed the start.
void Game::moveTo(int square, bool collectAtStart) {
    const int id = currentPlayer();
    const bool passedStart = square <= at(id).position;
    at(id).position = square;
    if (passedStart && collectAtStart) {
        const bool landed = board_[static_cast<std::size_t>(square)].type == SquareType::Start;
        const int bonus = config_.startBonus * (config_.doubleStart && landed ? 2 : 1);
        at(id).cash += bonus;
        add({EventType::StartBonus, id, square, bonus});
    }
}

void Game::resolveSquare(CardRent cardRent) {
    const int id = currentPlayer();
    Square& square = currentSquare();

    if (square.type == SquareType::Tax) {
        owe({{{square.price, -1}, EventType::TaxPaid}});
    } else if (config_.prison && square.type == SquareType::Arrest) {
        arrest();
        finishTurn();
    } else if (config_.prison && (square.type == SquareType::Fortune || square.type == SquareType::Council)) {
        drawCard(square.type == SquareType::Fortune ? fortuneDeck : councilDeck);
    } else if (square.isProperty() && !square.owner) {
        offer(square.price, Phase::AwaitBuy);
    } else if (square.isProperty() && *square.owner != id) {
        payRent(square, cardRent);
    } else if (square.isProperty() && config_.buildOnLanding && square.level < square.maxLevel()) {
        offer(square.buildPrice, Phase::AwaitBuild);
    } else if (square.type == SquareType::Rest && pot_ > 0) {
        const int amount = pot_;
        pot_ = 0;
        at(id).cash += amount;
        add({EventType::PotCollected, id, at(id).position, amount});
        finishTurn();
    } else {
        add({EventType::NothingToDo, id, at(id).position});
        finishTurn();
    }
}

void Game::arrest() {
    Player& player = at(currentPlayer());
    player.position = nextSquare(SquareType::Prison);
    player.prisonTurn = 1;
    extraRoll_ = false;
    add({EventType::Arrested, currentPlayer(), player.position});
}

void Game::leavePrison(bool withCard) {
    const int id = currentPlayer();
    Player& player = at(id);
    if (phase_ != Phase::AwaitRoll || player.prisonTurn == 0) {
        throw std::logic_error("You are not in prison.");
    }
    if (withCard) {
        if (player.prisonCards.empty()) {
            throw std::logic_error("You have no card to leave the prison.");
        }
        player.prisonCards.pop_back();
        add({EventType::LeftByCard, id, player.position});
    } else {
        if (player.cash < prisonFine) {
            throw std::logic_error("You cannot afford the fine.");
        }
        player.cash -= prisonFine;
        payBank(prisonFine);
        add({EventType::Paid, id, player.position, prisonFine, prisonFine});
    }
    player.prisonTurn = 0;
}

int Game::nextSquare(SquareType type) const {
    const std::size_t size = board_.size();
    const auto from = static_cast<std::size_t>(at(currentPlayer()).position);
    for (std::size_t step = 1; step <= size; ++step) {
        if (board_[(from + step) % size].type == type) {
            return static_cast<int>((from + step) % size);
        }
    }
    throw std::logic_error("The board has no such square.");
}

// Taking a random card from those left is the same as shuffling the deck first.
void Game::drawCard(int deck) {
    std::vector<int>& left = decks_.at(static_cast<std::size_t>(deck));
    const std::vector<Card>& all = cards(deck);
    if (left.empty()) {
        const bool kept = std::any_of(players_.begin(), players_.end(), [deck](const Player& player) {
            return std::count(player.prisonCards.begin(), player.prisonCards.end(), deck) > 0;
        });
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (!kept || all[i].action != CardAction::PrisonCard) {
                left.push_back(static_cast<int>(i));
            }
        }
    }
    const auto drawn = left.begin() + random_->between(0, static_cast<int>(left.size()) - 1);
    const int number = *drawn;
    left.erase(drawn);
    add({EventType::CardDrawn, currentPlayer(), at(currentPlayer()).position, number, 0, deck});
    playCard(all[static_cast<std::size_t>(number)], deck);
}

void Game::playCard(const Card& card, int deck) {
    const int id = currentPlayer();
    const auto go = [this, id](int square, bool collectAtStart, CardRent cardRent) {
        add({EventType::CardMoved, id, square});
        moveTo(square, collectAtStart);
        resolveSquare(cardRent);
    };
    switch (card.action) {
        case CardAction::MoveTo: go(card.value, true, CardRent::None); return;
        case CardAction::MoveBack: {
            const int size = static_cast<int>(board_.size());
            go((at(id).position - card.value + size) % size, false, CardRent::None);
            return;
        }
        case CardAction::NextGate: go(nextSquare(SquareType::Gate), true, CardRent::DoubleGate); return;
        case CardAction::NextUtility: go(nextSquare(SquareType::Utility), true, CardRent::TenTimesDice); return;
        case CardAction::Arrest: arrest(); break;
        case CardAction::PrisonCard: at(id).prisonCards.push_back(deck); break;
        case CardAction::Receive:
            at(id).cash += card.value;
            add({EventType::Received, id, at(id).position, card.value});
            break;
        case CardAction::Pay: owe({{{card.value, -1}, EventType::Paid}}); return;
        case CardAction::PayEach: {
            std::vector<Bill> bills;
            for (int other : order_) {
                if (other != id && !at(other).bankrupt) {
                    bills.push_back({{card.value, other}, EventType::Paid});
                }
            }
            owe(bills);
            return;
        }
        case CardAction::CollectEach:
            for (int other : order_) {
                const int amount = std::min(card.value, at(other).cash);
                if (other != id && amount > 0) {
                    at(other).cash -= amount;
                    at(id).cash += amount;
                    add({EventType::Received, id, at(id).position, amount, 0, other});
                }
            }
            break;
        case CardAction::Repairs: {
            int due = 0;
            for (const Square& square : board_) {
                if (square.owner == id) {
                    due += square.hasHotel() ? card.hotelValue : square.level * card.value;
                }
            }
            if (due > 0) {
                owe({{{due, -1}, EventType::Paid}});
                return;
            }
            break;
        }
    }
    finishTurn();
}

void Game::offer(int price, Phase next) {
    const int id = currentPlayer();
    if (at(id).cash < price) {
        add({EventType::CannotAfford, id, at(id).position, price});
        notBought();
        return;
    }
    phase_ = next;
}

int Game::decisionPrice() const {
    if (phase_ == Phase::AwaitBuy) {
        return currentSquare().price;
    }
    if (phase_ == Phase::AwaitBuild) {
        return currentSquare().buildPrice;
    }
    return 0;
}

void Game::decide(bool accept) {
    if (phase_ != Phase::AwaitBuy && phase_ != Phase::AwaitBuild) {
        throw std::logic_error("There is nothing to decide.");
    }
    const int id = currentPlayer();
    Player& player = at(id);
    Square& square = currentSquare();
    const int price = decisionPrice();

    if (!accept) {
        add({EventType::Declined, id, player.position, price});
        notBought();
        return;
    }
    if (phase_ == Phase::AwaitBuy) {
        player.cash -= price;
        square.owner = id;
        add({EventType::Bought, id, player.position, price});
    } else {
        player.cash -= price;
        ++square.level;
        add({EventType::Built, id, player.position, price, 0, -1, square.hasHotel()});
    }
    finishTurn();
}

void Game::notBought() {
    const int square = at(currentPlayer()).position;
    if (!config_.auctions || currentSquare().owner) {
        finishTurn();
        return;
    }
    startAuction(square);
}

// The next player starts; the one who did not buy may bid too, as the last.
void Game::startAuction(int square) {
    auction_ = {square};
    for (std::size_t i = 1; i <= order_.size(); ++i) {
        const int id = order_[(turn_ + i) % order_.size()];
        if (!at(id).bankrupt) {
            auction_.bidders.push_back(id);
        }
    }
    add({EventType::AuctionStarted, -1, square});
    continueAuction();
}

void Game::bid(int amount) {
    if (phase_ != Phase::AwaitBid) {
        throw std::logic_error("There is no auction.");
    }
    const int id = actor();
    if (amount < minimumBid() || amount > at(id).cash) {
        throw std::logic_error("Bid at least " + std::to_string(minimumBid()) + " florins, and no more than you have.");
    }
    auction_.bid = amount;
    auction_.leader = id;
    std::rotate(auction_.bidders.begin(), auction_.bidders.begin() + 1, auction_.bidders.end());
    add({EventType::Bid, id, auction_.square, amount});
    continueAuction();
}

void Game::pass() {
    if (phase_ != Phase::AwaitBid) {
        throw std::logic_error("There is no auction.");
    }
    auction_.bidders.erase(auction_.bidders.begin());
    continueAuction();
}

void Game::continueAuction() {
    std::vector<int>& bidders = auction_.bidders;
    // Players who cannot raise the bid drop out.
    bidders.erase(std::remove_if(bidders.begin(), bidders.end(),
                                 [this](int id) { return id != auction_.leader && at(id).cash < minimumBid(); }),
                  bidders.end());

    if (bidders.empty()) {
        add({EventType::AuctionUnsold, -1, auction_.square});
        nextAuction();
    } else if (bidders.size() == 1 && bidders.front() == auction_.leader) {
        at(auction_.leader).cash -= auction_.bid;
        board_[static_cast<std::size_t>(auction_.square)].owner = auction_.leader;
        add({EventType::AuctionWon, auction_.leader, auction_.square, auction_.bid});
        nextAuction();
    } else {
        phase_ = Phase::AwaitBid;
    }
}

void Game::nextAuction() {
    if (toAuction_.empty()) {
        finishTurn();
        return;
    }
    const int square = toAuction_.front();
    toAuction_.erase(toAuction_.begin());
    startAuction(square);
}

bool Game::tradable(int index) const {
    const Square& square = board_.at(static_cast<std::size_t>(index));
    return square.owner && std::all_of(board_.begin(), board_.end(), [&square](const Square& other) {
               return other.group != square.group || other.level == 0;
           });
}

void Game::propose(const Trade& trade) {
    if (!canTrade() || trade.from != currentPlayer()) {
        throw std::logic_error("You can only propose a trade before you roll.");
    }
    const int count = static_cast<int>(players_.size());
    if (trade.to < 0 || trade.to >= count || trade.to == trade.from || at(trade.to).bankrupt) {
        throw std::logic_error("Choose another player to trade with.");
    }
    if (trade.give.empty() && trade.take.empty() && trade.giveCards == 0 && trade.takeCards == 0) {
        throw std::logic_error("A trade needs at least one property or prison card.");
    }
    const auto hasCards = [this](int player, int wanted) {
        return wanted >= 0 && wanted <= static_cast<int>(at(player).prisonCards.size());
    };
    if (!hasCards(trade.from, trade.giveCards) || !hasCards(trade.to, trade.takeCards)) {
        throw std::logic_error("There are not enough prison cards for this trade.");
    }
    const auto check = [this](const std::vector<int>& squares, int owner) {
        for (int square : squares) {
            const bool onBoard = square >= 0 && square < static_cast<int>(board_.size());
            if (!onBoard || !tradable(square) || board_[static_cast<std::size_t>(square)].owner != owner ||
                std::count(squares.begin(), squares.end(), square) != 1) {
                throw std::logic_error("One of these properties cannot be traded.");
            }
        }
    };
    check(trade.give, trade.from);
    check(trade.take, trade.to);
    if (trade.cash > at(trade.from).cash || trade.cash < -at(trade.to).cash) {
        throw std::logic_error("There is not enough money for this trade.");
    }
    trade_ = trade;
    phase_ = Phase::AwaitTrade;
    Event event{EventType::TradeOffered, trade.from, -1, 0, 0, trade.to};
    event.trade = trade;
    add(event);
}

void Game::answer(bool accept) {
    if (phase_ != Phase::AwaitTrade) {
        throw std::logic_error("There is no trade to answer.");
    }
    if (accept) {
        for (int square : trade_.give) {
            board_[static_cast<std::size_t>(square)].owner = trade_.to;
        }
        for (int square : trade_.take) {
            board_[static_cast<std::size_t>(square)].owner = trade_.from;
        }
        const auto moveCards = [this](int from, int to, int count) {
            for (; count > 0; --count) {
                at(to).prisonCards.push_back(at(from).prisonCards.back());
                at(from).prisonCards.pop_back();
            }
        };
        // The given cards go below the others, so that they are not taken straight back.
        moveCards(trade_.from, trade_.to, trade_.giveCards);
        std::rotate(at(trade_.to).prisonCards.begin(), at(trade_.to).prisonCards.end() - trade_.giveCards,
                    at(trade_.to).prisonCards.end());
        moveCards(trade_.to, trade_.from, trade_.takeCards);
        at(trade_.from).cash -= trade_.cash;
        at(trade_.to).cash += trade_.cash;
    } else {
        refused_.emplace_back(trade_, round_);
    }
    add({accept ? EventType::TradeAccepted : EventType::TradeRefused, trade_.to, -1, 0, 0, trade_.from});
    phase_ = Phase::AwaitRoll;
}

int Game::groupCount(int player, int group) const {
    return static_cast<int>(std::count_if(board_.begin(), board_.end(), [&](const Square& square) {
        return square.group == group && square.owner == player;
    }));
}

bool Game::ownsGroup(int player, int group) const {
    return group >= 0 && std::all_of(board_.begin(), board_.end(), [&](const Square& square) {
               return square.group != group || square.owner == player;
           });
}

int Game::rent(int index) const {
    const Square& square = board_.at(static_cast<std::size_t>(index));
    if (!square.isProperty() || square.mortgaged) {
        return 0;
    }
    if (square.type == SquareType::Gate || square.type == SquareType::Utility) {
        const int owned = square.owner ? groupCount(*square.owner, square.group) : 1;
        return square.rents[static_cast<std::size_t>(owned - 1)];
    }
    const int base = square.rents[static_cast<std::size_t>(square.level)];
    const bool doubled = square.level == 0 && square.owner && ownsGroup(*square.owner, square.group);
    return doubled ? 2 * base : base;
}

int Game::housesLeft() const {
    int used = 0;
    for (const Square& square : board_) {
        used += square.hasHotel() ? 0 : square.level;
    }
    return config_.houses - used;
}

int Game::hotelsLeft() const {
    return config_.hotels - static_cast<int>(std::count_if(board_.begin(), board_.end(),
                                                           [](const Square& square) { return square.hasHotel(); }));
}

std::vector<int> Game::buildable() const {
    std::vector<int> result;
    if (config_.buildOnLanding || phase_ != Phase::AwaitRoll) {
        return result;
    }
    const int id = currentPlayer();
    for (std::size_t i = 0; i < board_.size(); ++i) {
        const Square& square = board_[i];
        if (square.owner != id || square.level >= square.maxLevel() || at(id).cash < square.buildPrice ||
            !ownsGroup(id, square.group) || groupMortgaged(square.group)) {
            continue;
        }
        const bool even = std::all_of(board_.begin(), board_.end(), [&square](const Square& other) {
            return other.group != square.group || other.level >= square.level;
        });
        const bool nextIsHotel = square.level + 1 == square.maxLevel();
        if (even && (nextIsHotel ? hotelsLeft() : housesLeft()) > 0) {
            result.push_back(static_cast<int>(i));
        }
    }
    return result;
}

void Game::build(int index) {
    const std::vector<int> allowed = buildable();
    if (std::find(allowed.begin(), allowed.end(), index) == allowed.end()) {
        throw std::logic_error("You cannot build there now.");
    }
    const int id = currentPlayer();
    Square& square = board_[static_cast<std::size_t>(index)];
    at(id).cash -= square.buildPrice;
    ++square.level;
    add({EventType::Built, id, index, square.buildPrice, 0, -1, square.hasHotel()});
}

bool Game::groupMortgaged(int group) const {
    return std::any_of(board_.begin(), board_.end(),
                       [group](const Square& square) { return square.group == group && square.mortgaged; });
}

int Game::highestLevel(int group) const {
    int highest = 0;
    for (const Square& square : board_) {
        highest = std::max(highest, square.group == group ? square.level : 0);
    }
    return highest;
}

std::vector<int> Game::mortgageable() const {
    std::vector<int> result;
    const bool allowed = config_.mortgages && (phase_ == Phase::AwaitRoll || phase_ == Phase::AwaitPayment);
    for (std::size_t i = 0; allowed && i < board_.size(); ++i) {
        const Square& square = board_[i];
        if (square.owner == currentPlayer() && !square.mortgaged && highestLevel(square.group) == 0) {
            result.push_back(static_cast<int>(i));
        }
    }
    return result;
}

std::vector<int> Game::sellable() const {
    std::vector<int> result;
    const bool allowed = config_.mortgages && (phase_ == Phase::AwaitRoll || phase_ == Phase::AwaitPayment);
    for (std::size_t i = 0; allowed && i < board_.size(); ++i) {
        const Square& square = board_[i];
        // Evenly: only where most buildings are.
        if (square.owner == currentPlayer() && square.level > 0 && square.level == highestLevel(square.group)) {
            result.push_back(static_cast<int>(i));
        }
    }
    return result;
}

std::vector<int> Game::redeemable() const {
    std::vector<int> result;
    for (std::size_t i = 0; phase_ == Phase::AwaitRoll && i < board_.size(); ++i) {
        const Square& square = board_[i];
        if (square.owner == currentPlayer() && square.mortgaged && at(currentPlayer()).cash >= square.redemption()) {
            result.push_back(static_cast<int>(i));
        }
    }
    return result;
}

// A hotel becomes four houses. If the bank has too few, all buildings of the
// group are sold together.
int Game::salePrice(int index) const {
    const Square& square = board_.at(static_cast<std::size_t>(index));
    if (!square.hasHotel() || housesLeft() >= square.level - 1) {
        return square.buildPrice / 2;
    }
    int total = 0;
    for (const Square& other : board_) {
        total += other.group == square.group ? other.level * (other.buildPrice / 2) : 0;
    }
    return total;
}

namespace {

void requireOneOf(const std::vector<int>& allowed, int square, const char* message) {
    if (std::find(allowed.begin(), allowed.end(), square) == allowed.end()) {
        throw std::logic_error(message);
    }
}

}  // namespace

void Game::mortgage(int index) {
    requireOneOf(mortgageable(), index, "You cannot mortgage that now.");
    Square& square = board_[static_cast<std::size_t>(index)];
    square.mortgaged = true;
    at(currentPlayer()).cash += square.mortgage();
    add({EventType::Mortgaged, currentPlayer(), index, square.mortgage()});
    if (phase_ == Phase::AwaitPayment) {
        settle();
    }
}

void Game::redeem(int index) {
    requireOneOf(redeemable(), index, "You cannot pay off that mortgage now.");
    Square& square = board_[static_cast<std::size_t>(index)];
    square.mortgaged = false;
    at(currentPlayer()).cash -= square.redemption();
    add({EventType::Redeemed, currentPlayer(), index, square.redemption()});
}

void Game::sellBuilding(int index) {
    requireOneOf(sellable(), index, "You cannot sell a building there now.");
    Square& square = board_[static_cast<std::size_t>(index)];
    const int price = salePrice(index);
    const bool wholeGroup = square.hasHotel() && housesLeft() < square.level - 1;
    Event event{EventType::SoldBuilding, currentPlayer(), index, price};
    event.hotel = square.hasHotel();
    if (wholeGroup) {
        event.type = EventType::SoldEverything;
        for (Square& other : board_) {
            other.level = other.group == square.group ? 0 : other.level;
        }
    } else {
        --square.level;
    }
    at(currentPlayer()).cash += price;
    add(event);
    if (phase_ == Phase::AwaitPayment) {
        settle();
    }
}

// Everything the current player could still turn into money.
int Game::raisable() const {
    int total = 0;
    for (const Square& square : board_) {
        if (config_.mortgages && square.owner == currentPlayer()) {
            total += square.level * (square.buildPrice / 2) + (square.mortgaged ? 0 : square.mortgage());
        }
    }
    return total;
}

void Game::owe(std::vector<Bill> bills, Then then) {
    debts_ = std::move(bills);
    then_ = then;
    settle();
}

// Pays the waiting debts in order. It stops when money must be raised first, and
// goes on from there after a sale or a mortgage.
void Game::settle() {
    const int id = currentPlayer();
    while (!debts_.empty()) {
        const Bill bill = debts_.front();
        const int due = bill.debt.amount;
        const int creditor = bill.debt.creditor;
        if (at(id).cash < due && at(id).cash + raisable() >= due) {
            if (phase_ != Phase::AwaitPayment) {
                phase_ = Phase::AwaitPayment;
                add({EventType::MustRaise, id, at(id).position, due, due, creditor});
            }
            return;
        }
        phase_ = Phase::AwaitRoll;
        if (at(id).cash < due) {
            debts_.clear();
            goBankrupt(creditor, due);
            nextAuction();
            return;
        }
        debts_.erase(debts_.begin());
        at(id).cash -= due;
        if (creditor >= 0) {
            at(creditor).cash += due;
        } else {
            payBank(due);
        }
        add({bill.type, id, at(id).position, due, due, creditor});
    }
    if (then_ == Then::MoveByDice) {
        moveByDice();
    } else {
        finishTurn();
    }
}

// Taxes, fines and cards. The bank keeps it, unless the house rule collects it.
void Game::payBank(int amount) { pot_ += config_.pot ? amount : 0; }

void Game::payRent(const Square& square, CardRent cardRent) {
    if (square.mortgaged) {
        add({EventType::NoRent, currentPlayer(), at(currentPlayer()).position});
        finishTurn();
        return;
    }
    int due = rent(at(currentPlayer()).position);
    if (square.type == SquareType::Utility) {
        due = (cardRent == CardRent::TenTimesDice ? 10 : due) * lastDice_.total();
    } else if (cardRent == CardRent::DoubleGate) {
        due *= 2;
    }
    owe({{{due, *square.owner}, EventType::RentPaid}});
}

void Game::goBankrupt(int creditor, int due) {
    const int id = currentPlayer();
    Player& player = at(id);
    const int buildings = [this, id] {
        int total = 0;
        for (const Square& square : board_) {
            total += config_.mortgages && square.owner == id ? square.level * (square.buildPrice / 2) : 0;
        }
        return total;
    }();
    if (buildings > 0) {
        player.cash += buildings;
        add({EventType::SoldEverything, id, -1, buildings});
    }
    add({EventType::Bankrupt, id, player.position, player.cash, due, creditor});
    if (creditor >= 0) {
        at(creditor).cash += player.cash;
    }
    player.cash = 0;
    player.bankrupt = true;
    player.prisonTurn = 0;

    int passedOn = 0;
    for (std::size_t i = 0; i < board_.size(); ++i) {
        Square& square = board_[i];
        if (square.owner != id) {
            continue;
        }
        if (config_.mortgages && creditor >= 0) {
            square.owner = creditor;
            square.level = 0;
            ++passedOn;
        } else {
            square.release();
            // The bank sells what it gets, unless the game ends here.
            if (config_.mortgages && config_.auctions && activePlayers() > 1) {
                toAuction_.push_back(static_cast<int>(i));
            }
        }
    }
    if (config_.mortgages && creditor >= 0) {
        std::vector<int>& cards = at(creditor).prisonCards;
        cards.insert(cards.end(), player.prisonCards.begin(), player.prisonCards.end());
    }
    player.prisonCards.clear();
    if (passedOn > 0) {
        add({EventType::TookOver, creditor, -1, passedOn, 0, id});
    }
}

int Game::score(int player) const {
    int total = at(player).cash;
    for (const Square& square : board_) {
        if (square.owner == player) {
            total += square.value();
        }
    }
    return total;
}

int Game::activePlayers() const {
    return static_cast<int>(
        std::count_if(players_.begin(), players_.end(), [](const Player& p) { return !p.bankrupt; }));
}

void Game::finishTurn() {
    if (activePlayers() == 1) {
        finishGame(EventType::LastStanding);
        return;
    }
    phase_ = Phase::AwaitRoll;
    const bool rollAgain = extraRoll_ && !at(currentPlayer()).bankrupt;
    extraRoll_ = false;
    if (rollAgain) {
        add({EventType::ExtraRoll, currentPlayer()});
        return;
    }
    doubles_ = 0;
    proposed_ = false;
    do {
        ++turn_;
        if (turn_ == order_.size()) {
            if (round_ == config_.maxRounds) {
                --turn_;
                finishGame(EventType::RoundLimit);
                return;
            }
            turn_ = 0;
            ++round_;
            add({EventType::RoundStarted, -1, -1, round_});
            recordTotals();
        }
    } while (at(currentPlayer()).bankrupt);
}

void Game::recordTotals() {
    std::vector<int>& now = totals_.emplace_back();
    for (std::size_t id = 0; id < players_.size(); ++id) {
        now.push_back(score(static_cast<int>(id)));
    }
}

void Game::finishGame(EventType reason) {
    phase_ = Phase::Over;
    recordTotals();
    add({reason});

    int best = -1;
    for (int id : order_) {
        if (!at(id).bankrupt) {
            best = std::max(best, score(id));
        }
    }
    for (int id : order_) {
        if (!at(id).bankrupt && score(id) == best) {
            winners_.push_back(id);
            add({EventType::Winner, id, -1, best});
        }
    }
}

}  // namespace florin
