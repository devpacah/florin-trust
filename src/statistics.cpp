#include "statistics.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace florin {

Statistics statistics(const Game& game) {
    Statistics result;
    result.players.resize(game.players().size());
    std::vector<int> visits(game.board().size());
    std::vector<int> earned(game.board().size());
    int round = 0;
    const auto of = [&result](int id) -> PlayerStatistics& { return result.players[static_cast<std::size_t>(id)]; };

    for (const Event& event : game.events()) {
        switch (event.type) {
            case EventType::RoundStarted: round = event.amount; break;
            case EventType::Moved:
            case EventType::CardMoved: ++visits[static_cast<std::size_t>(event.square)]; break;
            case EventType::RentPaid:
                of(event.player).rentPaid += event.amount;
                of(event.other).rentReceived += event.amount;
                earned[static_cast<std::size_t>(event.square)] += event.amount;
                if (event.amount > result.highestRent.amount) {
                    result.highestRent = event;
                }
                break;
            case EventType::Bought:
            case EventType::AuctionWon: ++of(event.player).properties; break;
            case EventType::Built: ++of(event.player).buildings; break;
            case EventType::TradeAccepted:
                ++of(event.player).trades;
                ++of(event.other).trades;
                break;
            case EventType::Arrested: ++of(event.player).arrests; break;
            case EventType::Bankrupt: of(event.player).bankruptIn = round; break;
            default: break;
        }
    }
    const auto most = [](const std::vector<int>& counts, int& square, int& count) {
        const auto best = std::max_element(counts.begin(), counts.end());
        if (best != counts.end() && *best > 0) {
            square = static_cast<int>(best - counts.begin());
            count = *best;
        }
    };
    most(visits, result.mostVisited, result.visits);
    most(earned, result.bestEarner, result.earned);
    return result;
}

}  // namespace florin
