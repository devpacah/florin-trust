#pragma once

#include <vector>

#include "game.h"

namespace florin {

struct PlayerStatistics {
    int rentReceived = 0;
    int rentPaid = 0;
    int properties = 0;  // bought or won in an auction
    int buildings = 0;
    int trades = 0;
    int arrests = 0;
    int bankruptIn = 0;  // the round, or 0
};

struct Statistics {
    std::vector<PlayerStatistics> players;
    int mostVisited = -1;  // square
    int visits = 0;
    int bestEarner = -1;  // square with the highest rent in total
    int earned = 0;
    Event highestRent{EventType::RentPaid};  // amount 0 if nobody paid rent
};

// Counts what happened in a game from its events.
Statistics statistics(const Game& game);

}  // namespace florin
