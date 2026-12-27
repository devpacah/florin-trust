#include "game.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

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
        players_.push_back({setup.name, setup.human, config_.startingCash, 0, false});
    }
    order_ = rollForOrder(everyone);
    // Early players claim squares first, so later ones start with more cash.
    for (std::size_t seat = 1; seat < order_.size() && config_.seatBonus > 0; ++seat) {
        const int bonus = config_.seatBonus * static_cast<int>(seat);
        at(order_[seat]).cash += bonus;
        add({EventType::SeatBonus, order_[seat], -1, bonus});
    }
    add({EventType::RoundStarted, -1, -1, round_});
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
    std::stable_sort(rolls.begin(), rolls.end(),
                     [](const auto& a, const auto& b) { return a.first > b.first; });

    std::vector<int> result;
    for (auto first = rolls.begin(); first != rolls.end();) {
        const auto last = std::find_if(first, rolls.end(),
                                       [first](const auto& roll) { return roll.first != first->first; });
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

Square& Game::currentSquare() {
    return board_[static_cast<std::size_t>(at(currentPlayer()).position)];
}

const Square& Game::currentSquare() const {
    return board_[static_cast<std::size_t>(at(currentPlayer()).position)];
}

void Game::roll() {
    if (phase_ != Phase::AwaitRoll) {
        throw std::logic_error("It is not time to roll the dice.");
    }
    const int id = currentPlayer();
    Player& player = at(id);
    const int size = static_cast<int>(board_.size());

    lastDice_ = rollDice();
    const int target = player.position + lastDice_.total();
    player.position = target % size;

    Event moved{EventType::Moved, id, player.position};
    moved.dice = lastDice_;
    add(moved);

    if (target >= size) {
        player.cash += config_.startBonus;
        add({EventType::StartBonus, id, player.position, config_.startBonus});
    }
    resolveSquare();
}

void Game::resolveSquare() {
    const int id = currentPlayer();
    Square& square = currentSquare();

    if (!square.isProperty()) {
        add({EventType::NothingToDo, id, at(id).position});
        finishTurn();
    } else if (!square.owner) {
        offer(square.price, Phase::AwaitBuy);
    } else if (*square.owner != id) {
        payRent(square);
        finishTurn();
    } else if (const auto price = square.nextBuildingPrice()) {
        offer(*price, Phase::AwaitBuild);
    } else {
        add({EventType::NothingToDo, id, at(id).position});
        finishTurn();
    }
}

void Game::offer(int price, Phase next) {
    const int id = currentPlayer();
    if (at(id).cash < price) {
        add({EventType::CannotAfford, id, at(id).position, price});
        finishTurn();
        return;
    }
    phase_ = next;
}

int Game::decisionPrice() const {
    if (phase_ == Phase::AwaitBuy) {
        return currentSquare().price;
    }
    if (phase_ == Phase::AwaitBuild) {
        return currentSquare().nextBuildingPrice().value_or(0);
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
    } else if (phase_ == Phase::AwaitBuy) {
        player.cash -= price;
        square.owner = id;
        add({EventType::Bought, id, player.position, price});
    } else {
        player.cash -= price;
        square.building = square.building == Building::None ? Building::House : Building::Hotel;
        add({EventType::Built, id, player.position, price});
    }
    finishTurn();
}

void Game::playCpuTurn() {
    if (phase_ == Phase::Over || at(currentPlayer()).human) {
        throw std::logic_error("It is not a computer player's turn.");
    }
    roll();
    if (phase_ == Phase::AwaitBuy || phase_ == Phase::AwaitBuild) {
        decide(cpuAccepts());
    }
}

bool Game::cpuAccepts() {
    const int id = currentPlayer();
    const CpuStyle style = config_.players[static_cast<std::size_t>(id)].style;
    if (at(id).cash - decisionPrice() < style.reserve) {
        return false;
    }
    return style.chance >= 100 || random_->between(1, 100) <= style.chance;
}

void Game::payRent(Square& square) {
    const int id = currentPlayer();
    Player& player = at(id);
    const int creditor = *square.owner;
    const int due = square.rent();

    if (due == 0) {
        add({EventType::NothingToDo, id, player.position});
        return;
    }
    if (player.cash < due) {
        goBankrupt(creditor, due);
        return;
    }
    player.cash -= due;
    at(creditor).cash += due;
    add({EventType::RentPaid, id, player.position, due, due, creditor});
}

void Game::goBankrupt(int creditor, int due) {
    const int id = currentPlayer();
    Player& player = at(id);
    add({EventType::Bankrupt, id, player.position, player.cash, due, creditor});
    at(creditor).cash += player.cash;
    player.cash = 0;
    player.bankrupt = true;
    for (Square& square : board_) {
        if (square.owner == id) {
            square.release();
        }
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
        }
    } while (at(currentPlayer()).bankrupt);
}

void Game::finishGame(EventType reason) {
    phase_ = Phase::Over;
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
