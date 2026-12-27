#include <doctest.h>

#include <algorithm>
#include <future>
#include <numeric>
#include <set>

#include "helpers.h"
#include "session.h"

using namespace florin;

namespace {

Game finish(const GameConfig& config, Mode mode, std::uint32_t seed) {
    auto random = std::make_unique<SeededRandom>(seed);
    Board board = makeBoard(mode, *random);
    Game game(config, std::move(board), std::move(random));
    while (game.phase() != Phase::Over) {
        game.playCpuTurn();
    }
    return game;
}

GameConfig cpuConfig(Mode mode, Level level, int players = 4, int rounds = 50) {
    GameSettings settings;
    settings.mode = mode;
    settings.people.clear();
    settings.players = players;
    settings.rounds = rounds;
    settings.level = level;
    return makeConfig(settings);
}

Game playGame(std::uint32_t seed, int rounds, int cash, int startBonus = 5, int players = 4) {
    GameConfig config = cpuConfig(Mode::Quick, Level::Hard, players, rounds);
    config.startingCash = cash;
    config.startBonus = startBonus;
    return finish(config, Mode::Quick, seed);
}

// How often the first of four players wins, against three of another style.
double firstPlayerWins(Mode mode, CpuStyle first, CpuStyle others) {
    double wins = 0;
    for (std::uint32_t seed = 0; seed < 1000; ++seed) {
        GameConfig config = cpuConfig(mode, Level::Normal);
        for (std::size_t i = 0; i < 4; ++i) {
            config.players[i].style = i == 0 ? first : others;
        }
        const Game game = finish(config, mode, seed);
        if (std::count(game.winners().begin(), game.winners().end(), 0) > 0) {
            wins += 1.0 / static_cast<double>(game.winners().size());
        }
    }
    return wins / 1000;
}

// Reads the events of a finished game and checks that every rule was kept.
void checkGame(const Game& game, int cash) {
    std::set<int> alive(game.turnOrder().begin(), game.turnOrder().end());
    std::vector<int> expected;  // players still to move this round
    int round = 0;
    int money = static_cast<int>(game.players().size()) * cash;
    int pot = 0;
    bool over = false;
    int rollsAgain = -1;
    int sameRoll = -1;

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
            case EventType::StayedInPrison:
            case EventType::LeftByDouble:
            case EventType::ThirdDouble:
            case EventType::Moved:
                // Leaving the prison is followed by a move with the same dice.
                if (event.type == EventType::Moved && sameRoll == event.player) {
                    sameRoll = -1;
                    break;
                }
                sameRoll = event.type == EventType::StayedInPrison || event.type == EventType::LeftByDouble
                               ? event.player
                               : -1;
                if (rollsAgain == event.player) {
                    rollsAgain = -1;
                    break;
                }
                REQUIRE(rollsAgain == -1);
                REQUIRE_FALSE(expected.empty());
                REQUIRE(event.player == expected.front());
                expected.erase(expected.begin());
                break;
            case EventType::ExtraRoll: rollsAgain = event.player; break;
            case EventType::PotCollected:
                REQUIRE(event.amount == pot);
                pot = 0;
                money += event.amount;
                break;
            case EventType::Received: money += event.other < 0 ? event.amount : 0; break;
            case EventType::TaxPaid:
            case EventType::Paid:
                money -= event.other < 0 ? event.amount : 0;
                pot += event.other < 0 && game.config().pot ? event.amount : 0;
                break;
            case EventType::Mortgaged:
            case EventType::SoldBuilding:
            case EventType::SoldEverything:
            case EventType::SeatBonus: money += event.amount; break;
            case EventType::StartBonus:
                REQUIRE(event.amount ==
                        game.config().startBonus * (game.config().doubleStart && event.square == 0 ? 2 : 1));
                money += event.amount;
                break;
            case EventType::Bought:
            case EventType::AuctionWon:
            case EventType::Redeemed:
            case EventType::Built: money -= event.amount; break;
            case EventType::Bankrupt:
                alive.erase(event.player);
                money -= event.other < 0 ? event.amount : 0;
                break;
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
    REQUIRE(pot == game.pot());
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
            REQUIRE(square.level == 0);
        }
    }
    REQUIRE_FALSE(game.winners().empty());
    for (int winner : game.winners()) {
        REQUIRE(alive.count(winner) == 1);
    }
}

void checkStandardGames(Level level) {
    int bankruptcies = 0;
    int hotels = 0;
    int trades = 0;
    int auctions = 0;
    int cardsDrawn = 0;
    int raised = 0;
    int lastStanding = 0;
    for (int players = 2; players <= 6; ++players) {
        for (std::uint32_t seed = 0; seed < 100; ++seed) {
            CAPTURE(players);
            CAPTURE(seed);
            const Game game = finish(cpuConfig(Mode::Standard, level, players, 100), Mode::Standard, seed);
            checkGame(game, 1500);
            REQUIRE(game.housesLeft() >= 0);
            REQUIRE(game.hotelsLeft() >= 0);
            for (const Square& square : game.board()) {
                for (const Square& other : game.board()) {
                    const bool uneven =
                        square.group >= 0 && square.group == other.group && square.level > other.level + 1;
                    REQUIRE_FALSE(uneven);
                }
                hotels += square.hasHotel() ? 1 : 0;
            }
            bankruptcies += countEvents(game, EventType::Bankrupt);
            trades += countEvents(game, EventType::TradeAccepted);
            auctions += countEvents(game, EventType::AuctionWon);
            raised += countEvents(game, EventType::MustRaise);
            cardsDrawn += countEvents(game, EventType::CardDrawn);
            lastStanding += countEvents(game, EventType::LastStanding);
        }
    }
    CHECK(bankruptcies > 100);
    CHECK(hotels > 50);
    CHECK(trades > 300);
    CHECK(auctions > 1000);
    CHECK(cardsDrawn > 1000);
    CHECK(raised > 100);
    CHECK(lastStanding > 300);  // of 500, within 100 rounds
}

void checkLevels(Mode mode) {
    const CpuStyle easy = cpuStyle(mode, Level::Easy);
    const CpuStyle normal = cpuStyle(mode, Level::Normal);
    const CpuStyle hard = cpuStyle(mode, Level::Hard);
    const auto play = [mode](CpuStyle first, CpuStyle others) {
        return std::async(std::launch::async, firstPlayerWins, mode, first, others);
    };
    auto normalWins = play(normal, easy);
    auto hardWins = play(hard, normal);
    auto easyWins = play(easy, hard);
    CHECK(normalWins.get() > 0.4);
    CHECK(hardWins.get() > 0.4);
    CHECK(easyWins.get() < 0.1);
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

TEST_CASE("Games with house rules keep every rule") {
    for (const Mode mode : {Mode::Quick, Mode::Standard}) {
        for (const bool auctions : {false, true}) {
            int won = 0;
            for (const int cash : {10, 100, 3000}) {
                for (std::uint32_t seed = 0; seed < 60; ++seed) {
                    CAPTURE(auctions);
                    CAPTURE(cash);
                    CAPTURE(seed);
                    GameConfig config = cpuConfig(mode, seed % 2 == 0 ? Level::Hard : Level::Normal, 4, 60);
                    config.startingCash = cash;
                    config.auctions = auctions;
                    const Game game = finish(config, mode, seed);
                    checkGame(game, cash);
                    won += countEvents(game, EventType::AuctionWon);
                }
            }
            CHECK((won > 0) == auctions);
        }
    }
}

TEST_CASE("The pot, double start and no trading keep every rule") {
    for (int rules = 0; rules < 8; ++rules) {
        CAPTURE(rules);
        int collected = 0;
        int trades = 0;
        for (std::uint32_t seed = 0; seed < 60; ++seed) {
            CAPTURE(seed);
            GameConfig config = cpuConfig(Mode::Standard, Level::Hard, 4, 60);
            config.pot = (rules & 1) != 0;
            config.doubleStart = (rules & 2) != 0;
            config.trading = (rules & 4) != 0;
            const Game game = finish(config, Mode::Standard, seed);
            checkGame(game, 1500);
            collected += countEvents(game, EventType::PotCollected);
            trades += countEvents(game, EventType::TradeOffered);
        }
        CHECK((collected > 0) == ((rules & 1) != 0));
        CHECK((trades > 0) == ((rules & 4) != 0));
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

TEST_SUITE_BEGIN("balance");

// BAL-01 and BAL-02, with wide limits so that only a real change in balance fails.
TEST_CASE("Buying pays off and bankruptcy is a real risk") {
    const CpuStyle hard = cpuStyle(Mode::Quick, Level::Hard);
    CHECK(firstPlayerWins(Mode::Quick, {1000000, 100}, hard) < 0.02);
    CHECK(firstPlayerWins(Mode::Quick, hard, hard) > 0.18);
    CHECK(firstPlayerWins(Mode::Quick, hard, hard) < 0.32);

    int withBankruptcy = 0;
    for (std::uint32_t seed = 0; seed < 1000; ++seed) {
        withBankruptcy += countEvents(playGame(seed, 50, 100), EventType::Bankrupt) > 0 ? 1 : 0;
    }
    CHECK(withBankruptcy > 950);
}

TEST_CASE("Most Quick games end before the round limit") {
    int lastStanding = 0;
    for (std::uint32_t seed = 0; seed < 1000; ++seed) {
        lastStanding += countEvents(playGame(seed, 50, 100), EventType::LastStanding);
    }
    CHECK(lastStanding > 700);
    CHECK(lastStanding < 920);  // but not so fast that the first rounds decide everything
}

TEST_CASE("Each computer level beats the one below on the Quick board") { checkLevels(Mode::Quick); }

TEST_SUITE_END();

TEST_SUITE_BEGIN("standard-easy");
TEST_CASE("Easy Standard games keep every rule") { checkStandardGames(Level::Easy); }
TEST_SUITE_END();

TEST_SUITE_BEGIN("standard-normal");
TEST_CASE("Normal Standard games keep every rule") { checkStandardGames(Level::Normal); }
TEST_SUITE_END();

TEST_SUITE_BEGIN("standard-hard");
TEST_CASE("Hard Standard games keep every rule") { checkStandardGames(Level::Hard); }
TEST_SUITE_END();

TEST_SUITE_BEGIN("standard-balance");
TEST_CASE("Each computer level beats the one below on the Standard board") { checkLevels(Mode::Standard); }
TEST_SUITE_END();
