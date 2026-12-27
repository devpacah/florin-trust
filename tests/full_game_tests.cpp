#include <doctest.h>

#include <algorithm>
#include <numeric>
#include <set>

#include "helpers.h"
#include "session.h"

using namespace florin;

namespace {

Game playGame(std::uint32_t seed, int rounds, int cash, int startBonus = 20, int players = 4) {
    auto random = std::make_unique<SeededRandom>(seed);
    Board board = makeQuickBoard(*random);
    GameConfig config = quickConfig({false, "", players, rounds});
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
    std::set<int> alive(game.turnOrder().begin(), game.turnOrder().end());
    std::vector<int> expected;  // players still to move this round
    int round = 0;
    int money = static_cast<int>(game.players().size()) * cash;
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
            case EventType::SeatBonus:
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

TEST_CASE("Games with 2 to 6 players keep every rule") {
    for (int players = 2; players <= 6; ++players) {
        for (std::uint32_t seed = 0; seed < 200; ++seed) {
            CAPTURE(players);
            CAPTURE(seed);
            checkGame(playGame(seed, 100, 100, 20, players), 100);
        }
    }
}

// BAL-01 and BAL-02, with wide limits so that only a real change in balance fails.
TEST_CASE("Buying pays off and bankruptcy is a real risk") {
    const CpuStyle careful{};
    const CpuStyle never{1000000, 100};
    const CpuStyle random{0, 25};
    const auto firstPlayerWins = [&careful](CpuStyle style) {
        double wins = 0;
        for (std::uint32_t seed = 0; seed < 1000; ++seed) {
            GameConfig config;
            config.players = {{"A", false, style}, {"B", false, careful}, {"C", false, careful}, {"D", false, careful}};
            auto source = std::make_unique<SeededRandom>(seed);
            Board board = makeQuickBoard(*source);
            Game game(config, std::move(board), std::move(source));
            while (game.phase() != Phase::Over) {
                game.playCpuTurn();
            }
            if (std::count(game.winners().begin(), game.winners().end(), 0) > 0) {
                wins += 1.0 / static_cast<double>(game.winners().size());
            }
        }
        return wins / 1000;
    };
    CHECK(firstPlayerWins(never) < 0.02);
    CHECK(firstPlayerWins(random) < 0.05);
    CHECK(firstPlayerWins(careful) > 0.18);
    CHECK(firstPlayerWins(careful) < 0.32);

    int withBankruptcy = 0;
    for (std::uint32_t seed = 0; seed < 1000; ++seed) {
        withBankruptcy += countEvents(playGame(seed, 50, 100), EventType::Bankrupt) > 0 ? 1 : 0;
    }
    CHECK(withBankruptcy > 300);
    CHECK(withBankruptcy < 650);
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
