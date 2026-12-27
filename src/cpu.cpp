// The decisions of computer players. They use the same moves as a person.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

#include "game.h"

namespace florin {
namespace {

constexpr int groups = 10;
constexpr int prisonCardWorth = 30;
constexpr int roundsBeforeAskingAgain = 5;

std::vector<int> ownersOf(const Board& board) {
    std::vector<int> owners;
    for (const Square& square : board) {
        owners.push_back(square.owner.value_or(-1));
    }
    return owners;
}

std::vector<int> ownersAfter(std::vector<int> owners, const Trade& trade) {
    for (int square : trade.give) {
        owners[static_cast<std::size_t>(square)] = trade.to;
    }
    for (int square : trade.take) {
        owners[static_cast<std::size_t>(square)] = trade.from;
    }
    return owners;
}

}  // namespace

const CpuStyle& Game::style(int player) const { return config_.players[static_cast<std::size_t>(player)].style; }

void Game::playCpuTurn() {
    if (phase_ == Phase::Over || at(actor()).human) {
        throw std::logic_error("It is not a computer player's turn.");
    }
    if (phase_ == Phase::AwaitBid) {
        cpuBid();
        return;
    }
    if (phase_ == Phase::AwaitTrade) {
        const int id = actor();
        const bool affordable = at(id).cash + trade_.cash >= std::min(at(id).cash, style(id).reserve);
        answer(affordable && tradeGain(id, trade_) > 0);
        return;
    }
    if (phase_ == Phase::AwaitPayment) {
        raiseMoney();
        return;
    }
    if (phase_ == Phase::AwaitRoll) {
        if (cpuPropose()) {
            return;  // the other player answers first
        }
        cpuRedeem();
        cpuBuild();
        cpuLeavePrison();
        roll();
    }
    if (phase_ == Phase::AwaitBuy || phase_ == Phase::AwaitBuild) {
        decide(cpuCanSpend(decisionPrice()));
    }
}

bool Game::cpuCanSpend(int price) {
    const int id = currentPlayer();
    if (at(id).cash - price < style(id).reserve) {
        return false;
    }
    return style(id).chance >= 100 || random_->between(1, 100) <= style(id).chance;
}

// Gives up what costs the least rent for the money it brings.
void Game::raiseMoney() {
    if (phase_ != Phase::AwaitPayment) {
        throw std::logic_error("There is nothing to pay.");
    }
    while (phase_ == Phase::AwaitPayment) {
        int best = -1;
        bool sell = false;
        double bestLoss = 0;
        const auto consider = [&](int index, bool isSale, double rentLost, int money) {
            const double loss = rentLost / money;
            if (best < 0 || loss < bestLoss) {
                best = index;
                sell = isSale;
                bestLoss = loss;
            }
        };
        for (int index : mortgageable()) {
            const Square& square = board_[static_cast<std::size_t>(index)];
            consider(index, false, rent(index) * (square.type == SquareType::Utility ? 7 : 1), square.mortgage());
        }
        for (int index : sellable()) {
            const std::vector<int>& rents = board_[static_cast<std::size_t>(index)].rents;
            const auto level = static_cast<std::size_t>(board_[static_cast<std::size_t>(index)].level);
            consider(index, true, rents[level] - rents[level - 1],
                     board_[static_cast<std::size_t>(index)].buildPrice / 2);
        }
        if (sell) {
            sellBuilding(best);
        } else {
            mortgage(best);
        }
    }
}

// Pays off mortgages with spare money, complete groups first.
void Game::cpuRedeem() {
    for (;;) {
        const int id = currentPlayer();
        int best = -1;
        int bestValue = 0;
        for (int index : redeemable()) {
            const Square& square = board_[static_cast<std::size_t>(index)];
            const int value = square.price + (ownsGroup(id, square.group) ? 1000 : 0);
            if (value > bestValue && at(id).cash - square.redemption() >= style(id).reserve) {
                best = index;
                bestValue = value;
            }
        }
        if (best < 0) {
            return;
        }
        redeem(best);
    }
}

// Builds where the rent grows most for the money, for as long as it can spend.
void Game::cpuBuild() {
    for (;;) {
        int best = -1;
        double bestGain = -1;
        for (int index : buildable()) {
            const Square& square = board_[static_cast<std::size_t>(index)];
            const double gain =
                static_cast<double>(square.rents[static_cast<std::size_t>(square.level) + 1] - rent(index)) /
                square.buildPrice;
            if (gain > bestGain) {
                best = index;
                bestGain = gain;
            }
        }
        if (best < 0 || !cpuCanSpend(board_[static_cast<std::size_t>(best)].buildPrice)) {
            return;
        }
        build(best);
    }
}

// Worth leaving early while there is property to buy. Later, prison is a safe place.
void Game::cpuLeavePrison() {
    const Player& player = at(currentPlayer());
    if (player.prisonTurn == 0) {
        return;
    }
    const bool propertyLeft = std::any_of(board_.begin(), board_.end(),
                                          [](const Square& square) { return square.isProperty() && !square.owner; });
    if (!propertyLeft) {
        return;
    }
    if (!player.prisonCards.empty()) {
        leavePrison(true);
    } else if (player.cash - prisonFine >= style(currentPlayer()).reserve) {
        leavePrison(false);
    }
}

// What a player's properties are worth, given an owner (or -1) for each square.
// Complete groups are worth more than their price while there are rounds left to
// earn it back. Higher values than these made computers overpay and lose.
double Game::estate(int player, const std::vector<int>& owners) const {
    std::array<int, groups> size{};
    std::array<int, groups> owned{};
    std::array<int, groups> price{};
    double total = 0;
    for (std::size_t i = 0; i < board_.size(); ++i) {
        const Square& square = board_[i];
        if (square.group < 0) {
            total += owners[i] == player ? square.price : 0;  // Quick has no groups
            continue;
        }
        const auto group = static_cast<std::size_t>(square.group);
        ++size[group];
        price[group] += square.price;
        if (owners[i] == player) {
            ++owned[group];
            total += square.price - (square.mortgaged ? square.mortgage() : 0);
        }
    }
    double extra = 0;
    for (std::size_t group = 0; group < groups; ++group) {
        if (group == 8) {
            constexpr std::array<int, 5> gateExtra{0, 0, 25, 75, 200};
            extra += gateExtra[static_cast<std::size_t>(owned[group])];
        } else if (size[group] > 0 && owned[group] == size[group]) {
            extra += (group == 9 ? 0.2 : 0.75) * price[group];
        }
    }
    const double time = std::min(10, config_.maxRounds - round_) / 10.0;
    return total + extra * time;
}

// How much better off a player is after a trade. Helping a rival counts against it.
double Game::tradeGain(int player, const Trade& trade) const {
    const int other = player == trade.from ? trade.to : trade.from;
    const std::vector<int> before = ownersOf(board_);
    const std::vector<int> after = ownersAfter(before, trade);
    const int paid = trade.cash + prisonCardWorth * (trade.giveCards - trade.takeCards);
    const int cash = player == trade.from ? -paid : paid;
    const double mine = estate(player, after) - estate(player, before) + cash;
    const double theirs = estate(other, after) - estate(other, before) - cash;
    return mine - rivalry() * theirs;
}

double Game::rivalry() const { return 0.5 / (activePlayers() - 1); }

// Looks for a trade that completes a group and that the other player should accept too.
bool Game::cpuPropose() {
    const int id = currentPlayer();
    if (!config_.trading || proposed_) {
        return false;
    }
    proposed_ = true;

    Trade best;
    double bestGain = 0;
    const auto missing = [this](int player, int group) {
        std::vector<int> squares;
        for (std::size_t i = 0; i < board_.size(); ++i) {
            if (board_[i].group == group && board_[i].owner != player) {
                squares.push_back(static_cast<int>(i));
            }
        }
        return squares;
    };
    const auto allOwnedBy = [this](const std::vector<int>& squares, int player) {
        return !squares.empty() && std::all_of(squares.begin(), squares.end(), [&](int square) {
            return board_[static_cast<std::size_t>(square)].owner == player && tradable(square);
        });
    };
    const double k = rivalry();

    for (int group = 0; group < groups; ++group) {
        const std::vector<int> take = missing(id, group);
        if (groupCount(id, group) == 0 || take.empty()) {
            continue;
        }
        const int to = board_[static_cast<std::size_t>(take.front())].owner.value_or(-1);
        if (to < 0 || !allOwnedBy(take, to)) {
            continue;
        }
        const bool asked = std::any_of(refused_.begin(), refused_.end(), [&](const auto& entry) {
            return entry.first.from == id && entry.first.to == to && round_ - entry.second < roundsBeforeAskingAgain;
        });
        if (asked) {
            continue;
        }
        // Offer only money, one property, or everything the other player needs for a group.
        std::vector<std::vector<int>> gifts{{}};
        for (std::size_t i = 0; i < board_.size(); ++i) {
            if (board_[i].owner == id && board_[i].group != group && tradable(static_cast<int>(i))) {
                gifts.push_back({static_cast<int>(i)});
            }
        }
        for (int other = 0; other < groups; ++other) {
            const std::vector<int> wanted = missing(to, other);
            if (other != group && wanted.size() > 1 && groupCount(to, other) > 0 && allOwnedBy(wanted, id)) {
                gifts.push_back(wanted);
            }
        }
        for (const std::vector<int>& give : gifts) {
            Trade trade{id, to, give, take, 0};
            // Both gain when the money is between these limits. Meet in the middle.
            const double most = tradeGain(id, trade) / (1 + k);
            const double least = -tradeGain(to, trade) / (1 + k);
            const int canPay = std::max(0, at(id).cash - style(id).reserve);
            const int canAsk = std::max(0, at(to).cash - style(to).reserve);
            const int middle = static_cast<int>(std::floor((most + least) / 2 / 5)) * 5;
            trade.cash = std::max(-canAsk, std::min(canPay, middle));
            const double gain = tradeGain(id, trade);
            if (gain > bestGain && tradeGain(to, trade) > 0) {
                best = trade;
                bestGain = gain;
            }
        }
    }
    if (best.from < 0) {
        return false;
    }
    propose(best);
    return true;
}

// Bids up to what the property is worth to it, or half of what a rival would gain.
void Game::cpuBid() {
    const int id = actor();
    const auto index = static_cast<std::size_t>(auction_.square);
    const int price = board_[index].price;
    const std::vector<int> before = ownersOf(board_);
    const auto worthTo = [&](int player) {
        std::vector<int> after = before;
        after[index] = player;
        return estate(player, after) - estate(player, before);
    };
    double worth = worthTo(id);
    for (std::size_t other = 0; other < players_.size(); ++other) {
        if (static_cast<int>(other) != id && !players_[other].bankrupt) {
            worth = std::max(worth, price + (worthTo(static_cast<int>(other)) - price) / 2);
        }
    }
    const int limit = std::min(static_cast<int>(worth), at(id).cash - style(id).reserve);
    if (limit < minimumBid()) {
        pass();
        return;
    }
    const int step = (price / 10 + config_.bidStep - 1) / config_.bidStep * config_.bidStep;
    bid(std::min(limit, std::max(minimumBid(), auction_.bid + step)));
}

}  // namespace florin
