#include <doctest.h>

#include <algorithm>
#include <numeric>
#include <set>

#include "helpers.h"
#include "session.h"

using namespace florin;

namespace {

Game playGame(std::uint32_t seed, int rounds, int cash, int startBonus = 20) {
    auto random = std::make_unique<SeededRandom>(seed);
    Board board = makeQuickBoard(*random);
    GameConfig config = quickConfig(false, rounds);
    config.startingCash = cash;
    config.startBonus = startBonus;
    Game game(config, std::move(board), std::move(random));
    while (game.phase() != Phase::Over) {
        game.playCpuTurn();
    }
    return game;
}

// Reads the events of a finished game and checks that every rule was kept.
void checkGame(const Game& game, int cash) {
    std::set<int> alive{0, 1, 2, 3};
    std::vector<int> expected;  // players still to move this round
    int round = 0;
    int money = 4 * cash;
    bool over = false;

    for (const Event& event : game.events()) {
        switch (event.type) {
            case EventType::RoundStarted:
                REQUIRE(expected.empty());
                REQUIRE(event.amount == ++round);
                for (int id : game.turnOrder()) {
                    if (alive.count(id) != 0) {
                        expected.push_back(id);
                    }
                }
                break;
            case EventType::Moved:
                REQUIRE_FALSE(expected.empty());
                REQUIRE(event.player == expected.front());
                expected.erase(expected.begin());
                break;
            case EventType::StartBonus: money += event.amount; break;
            case EventType::Bought:
            case EventType::Built: money -= event.amount; break;
            case EventType::Bankrupt: alive.erase(event.player); break;
            case EventType::LastStanding:
                REQUIRE(alive.size() == 1);
                over = true;
                break;
            case EventType::RoundLimit:
                REQUIRE(alive.size() > 1);
                REQUIRE(round == game.maxRounds());
                REQUIRE(expected.empty());
                over = true;
                break;
            default: break;
        }
    }
    REQUIRE(over);
    REQUIRE(countEvents(game, EventType::LastStanding) + countEvents(game, EventType::RoundLimit) == 1);

    int total = 0;
    for (const Player& player : game.players()) {
        REQUIRE(player.cash >= 0);
        total += player.cash;
    }
    REQUIRE(total == money);
    for (const Square& square : game.board()) {
        if (square.owner) {
            REQUIRE(alive.count(*square.owner) == 1);
        } else {
            REQUIRE(square.building == Building::None);
        }
    }
    REQUIRE_FALSE(game.winners().empty());
    for (int winner : game.winners()) {
        REQUIRE(alive.count(winner) == 1);
    }
}

}  // namespace

TEST_SUITE_BEGIN("full-games");

TEST_CASE("Normal games keep every rule") {
    for (std::uint32_t seed = 0; seed < 3000; ++seed) {
        CAPTURE(seed);
        checkGame(playGame(seed, 50, 100), 100);
    }
}

TEST_CASE("Poor players reach bankruptcy and last-player endings") {
    int bankruptcies = 0;
    int lastStanding = 0;
    for (std::uint32_t seed = 0; seed < 300; ++seed) {
        CAPTURE(seed);
        const Game game = playGame(seed, 1000, 60, 0);
        checkGame(game, 60);
        bankruptcies += countEvents(game, EventType::Bankrupt);
        lastStanding += countEvents(game, EventType::LastStanding);
    }
    CHECK(bankruptcies > 100);
    CHECK(lastStanding > 20);
    MESSAGE("bankruptcies: ", bankruptcies, ", last-player endings: ", lastStanding);
}

TEST_CASE("The same seed repeats the same game") {
    const Game first = playGame(7, 50, 100);
    const Game second = playGame(7, 50, 100);
    REQUIRE(first.events().size() == second.events().size());
    for (std::size_t i = 0; i < first.players().size(); ++i) {
        CHECK(first.players()[i].cash == second.players()[i].cash);
    }
}

TEST_SUITE_END();
