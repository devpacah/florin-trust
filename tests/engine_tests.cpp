#include <doctest.h>

#include <map>

#include "event_text.h"
#include "helpers.h"

using namespace florin;

TEST_SUITE_BEGIN("engine");

TEST_CASE("The quick board has the right squares") {
    for (std::uint32_t seed = 0; seed < 200; ++seed) {
        SeededRandom random(seed);
        const Board board = makeQuickBoard(random);
        std::map<SquareType, int> count;
        for (const Square& square : board) {
            ++count[square.type];
        }
        REQUIRE(board.size() == 28);
        CHECK(board[0].type == SquareType::Start);
        CHECK(board[7].type == SquareType::Corner);
        CHECK(board[14].type == SquareType::Corner);
        CHECK(board[21].type == SquareType::Corner);
        CHECK(count[SquareType::Economy] == 8);
        CHECK(count[SquareType::Standard] == 10);
        CHECK(count[SquareType::Luxury] == 6);
    }
}

TEST_CASE("Prices match the original game, with the new rents") {
    const auto check = [](SquareType type, int price, int building, std::array<int, 3> rents) {
        const Square square = makeSquare(type, "X");
        CHECK(square.price == price);
        CHECK(square.housePrice == building);
        CHECK(square.hotelPrice == building);
        CHECK(square.rents == rents);
    };
    check(SquareType::Economy, 6, 3, {3, 9, 18});
    check(SquareType::Standard, 10, 5, {5, 15, 30});
    check(SquareType::Luxury, 20, 10, {10, 30, 60});
    CHECK_FALSE(makeSquare(SquareType::Start, "X").isProperty());
    CHECK_FALSE(makeSquare(SquareType::Corner, "X").isProperty());
}

TEST_CASE("Random numbers are repeatable and cover the range") {
    SeededRandom first(42);
    SeededRandom second(42);
    std::map<int, int> count;
    for (int i = 0; i < 6000; ++i) {
        const int value = first.between(1, 6);
        CHECK(value == second.between(1, 6));
        ++count[value];
    }
    CHECK(count.size() == 6);
    for (const auto& [value, times] : count) {
        CHECK(value >= 1);
        CHECK(value <= 6);
        CHECK(times > 850);
        CHECK(times < 1150);
    }
}

// BUG-01: a tie that included the last player crashed the old game.
TEST_CASE("Ties in the turn order are rolled again") {
    GameConfig config;
    config.players = {{"A", true}, {"B", true}, {"C", true}, {"D", true}};
    const auto orderFor = [&config](std::vector<int> script) {
        return Game(config, luxuryBoard(), std::make_unique<ScriptedRandom>(std::move(script))).turnOrder();
    };
    SUBCASE("no tie") { CHECK(orderFor({1, 1, 6, 6, 3, 3, 2, 2}) == std::vector<int>{1, 2, 3, 0}); }
    SUBCASE("tie at the start") {
        CHECK(orderFor({6, 6, 6, 6, 3, 3, 2, 2, /* A, B */ 1, 1, 2, 2}) == std::vector<int>{1, 0, 2, 3});
    }
    SUBCASE("tie in the middle") {
        CHECK(orderFor({6, 6, 3, 3, 3, 3, 1, 1, /* B, C */ 1, 1, 2, 2}) == std::vector<int>{0, 2, 1, 3});
    }
    SUBCASE("tie at the end") {
        CHECK(orderFor({6, 6, 5, 5, 1, 1, 1, 1, /* C, D */ 1, 1, 2, 2}) == std::vector<int>{0, 1, 3, 2});
    }
    SUBCASE("everyone ties, then two tie again") {
        CHECK(orderFor({3, 3, 3, 3, 3, 3, 3, 3, /* all */ 1, 1, 6, 6, 1, 1, 5, 5, /* A, C */ 1, 2, 3, 3}) ==
              std::vector<int>{1, 3, 2, 0});
    }
    SUBCASE("two separate ties") {
        CHECK(orderFor({6, 6, 1, 1, 6, 6, 1, 1, /* A, C */ 1, 1, 2, 2, /* B, D */ 1, 1, 2, 2}) ==
              std::vector<int>{2, 0, 3, 1});
    }
}

// BUG-07 and the agreed rule that landing on the start also pays.
TEST_CASE("The start bonus is paid exactly when it is announced") {
    // A goes 12, 24, then the last roll. B always moves 7 or 14 to stay on corners.
    const auto play = [](int d1, int d2) {
        Game game = makeGame(2, luxuryBoard(), {6, 6, 3, 4, 6, 6, 3, 4, d1, d2, 3, 4});
        for (int i = 0; i < 2; ++i) {
            game.roll();
            game.decide(false);
            game.roll();
        }
        game.roll();
        return game;
    };
    SUBCASE("stopping before the start") {
        const Game game = play(1, 2);
        CHECK(game.players()[0].position == 27);
        CHECK(game.players()[0].cash == 100);
        CHECK(countEvents(game, EventType::StartBonus) == 0);
    }
    SUBCASE("landing on the start") {
        const Game game = play(1, 3);
        CHECK(game.players()[0].position == 0);
        CHECK(game.players()[0].cash == 120);
        CHECK(countEvents(game, EventType::StartBonus) == 1);
    }
    SUBCASE("passing the start") {
        const Game game = play(3, 3);
        CHECK(game.players()[0].position == 2);
        CHECK(game.players()[0].cash == 120);
        CHECK(countEvents(game, EventType::StartBonus) == 1);
    }
    SUBCASE("leaving the start pays nothing more") {
        Game game = play(1, 3);
        game.roll();  // B
        CHECK(game.players()[0].cash == 120);
        CHECK(countEvents(game, EventType::StartBonus) == 1);
    }
}

TEST_CASE("Leaving the start gives no bonus") {
    Game game = makeGame(2, luxuryBoard(), {1, 2});
    game.roll();
    CHECK(game.players()[0].cash == 100);
    CHECK(countEvents(game, EventType::StartBonus) == 0);
}

TEST_CASE("Buying a property") {
    SUBCASE("with exactly enough money") {
        Game game = makeGame(2, luxuryBoard(), {1, 2}, 20);
        game.roll();
        REQUIRE(game.phase() == Phase::AwaitBuy);
        CHECK(game.decisionPrice() == 20);
        game.decide(true);
        CHECK(game.players()[0].cash == 0);
        CHECK(game.board()[3].owner == 0);
        CHECK(game.currentPlayer() == 1);
    }
    SUBCASE("one florin short") {
        Game game = makeGame(2, luxuryBoard(), {1, 2}, 19);
        game.roll();
        CHECK(countEvents(game, EventType::CannotAfford) == 1);
        CHECK(game.players()[0].cash == 19);
        CHECK_FALSE(game.board()[3].owner);
        CHECK(game.currentPlayer() == 1);
    }
    SUBCASE("declining") {
        Game game = makeGame(2, luxuryBoard(), {1, 2});
        game.roll();
        game.decide(false);
        CHECK(game.players()[0].cash == 100);
        CHECK_FALSE(game.board()[3].owner);
    }
}

TEST_CASE("Building a house and then a hotel") {
    for (const Building start : {Building::None, Building::House}) {
        Board board = luxuryBoard();
        own(board, 3, 0, start);
        Game game = makeGame(2, board, {1, 2});
        game.roll();
        REQUIRE(game.phase() == Phase::AwaitBuild);
        CHECK(game.decisionPrice() == 10);
        game.decide(true);
        CHECK(game.players()[0].cash == 90);
        CHECK(game.board()[3].building == (start == Building::None ? Building::House : Building::Hotel));
    }
}

// BUG-03: the old game rolled again on the player's own hotel.
TEST_CASE("Landing on your own hotel ends the turn") {
    Board board = luxuryBoard();
    own(board, 3, 0, Building::Hotel);
    Game game = makeGame(2, board, {1, 2});
    game.roll();
    CHECK(game.phase() == Phase::AwaitRoll);
    CHECK(game.currentPlayer() == 1);
    CHECK(countEvents(game, EventType::Moved) == 1);
}

TEST_CASE("Rent goes to the owner") {
    const auto rentFor = [](Building building) {
        Board board = luxuryBoard();
        own(board, 3, 1, building);
        Game game = makeGame(2, board, {1, 2});
        game.roll();
        CHECK(game.players()[0].cash + game.players()[1].cash == 200);
        return game.players()[1].cash - 100;
    };
    CHECK(rentFor(Building::None) == 10);
    CHECK(rentFor(Building::House) == 30);
    CHECK(rentFor(Building::Hotel) == 60);
}

// BUG-05: a player with no money left is still playing.
TEST_CASE("Paying the last florin is not a bankruptcy") {
    Board board = luxuryBoard();
    own(board, 3, 1, Building::Hotel);
    Game game = makeGame(2, board, {1, 2}, 60);
    game.roll();
    CHECK(game.players()[0].cash == 0);
    CHECK_FALSE(game.players()[0].bankrupt);
    CHECK(game.phase() == Phase::AwaitRoll);
    CHECK(game.currentPlayer() == 1);
}

// BUG-08 and BUG-09.
TEST_CASE("Bankruptcy pays what is left and frees the properties") {
    Board board = luxuryBoard();
    own(board, 3, 1, Building::Hotel);
    own(board, 10, 0, Building::House);
    Game game = makeGame(3, board, {1, 2}, 59);
    game.roll();
    CHECK(game.players()[0].bankrupt);
    CHECK(game.players()[0].cash == 0);
    CHECK(game.players()[1].cash == 118);
    CHECK_FALSE(game.board()[10].owner);
    CHECK(game.board()[10].building == Building::None);
    CHECK(countEvents(game, EventType::Moved) == 1);

    const auto event = std::find_if(game.events().begin(), game.events().end(),
                                    [](const Event& e) { return e.type == EventType::Bankrupt; });
    REQUIRE(event != game.events().end());
    CHECK(describe(game, *event) == "A owed 60 florins to B on S3, had only 59 and went bankrupt.");
}

// BUG-04: the player after a bankrupt player lost a turn.
TEST_CASE("Nobody is skipped after a bankruptcy") {
    for (int loser = 0; loser < 4; ++loser) {
        CAPTURE(loser);
        const int owner = loser == 0 ? 1 : 0;
        Board board = luxuryBoard();
        own(board, 3, owner, Building::Hotel);
        std::vector<int> rolls;
        for (int player = 0; player < 4; ++player) {
            rolls.push_back(player == loser ? 1 : 3);
            rolls.push_back(player == loser ? 2 : 4);
        }
        rolls.insert(rolls.end(), {3, 4, 3, 4, 3, 4});
        Game game = makeGame(4, board, rolls, 59);

        std::vector<int> played;
        for (int i = 0; i < 7; ++i) {
            played.push_back(game.currentPlayer());
            game.roll();
        }
        std::vector<int> expected{0, 1, 2, 3};
        for (int player = 0; player < 4; ++player) {
            if (player != loser) {
                expected.push_back(player);
            }
        }
        CHECK(played == expected);
        CHECK(game.round() == 3);
    }
}

// BUG-05 and BUG-11.
TEST_CASE("The last player standing wins, announced once") {
    for (const int rounds : {2, 50}) {  // with 2, the win falls in the last round
        CAPTURE(rounds);
        Board board = luxuryBoard();
        own(board, 10, 0, Building::Hotel);
        Game last = makeGame(2, board, {3, 4, 3, 4, 3, 4, 1, 2}, 59, rounds);
        for (int i = 0; i < 4; ++i) {
            last.roll();
        }
        CHECK(last.phase() == Phase::Over);
        CHECK(last.winners() == std::vector<int>{0});
        CHECK(countEvents(last, EventType::LastStanding) == 1);
        CHECK(countEvents(last, EventType::RoundLimit) == 0);
        CHECK(countEvents(last, EventType::Winner) == 1);
    }
}

TEST_CASE("The round limit gives the win to the richest, and allows ties") {
    SUBCASE("shared win") {
        Game game = makeGame(2, luxuryBoard(), {3, 4, 3, 4, 3, 4, 3, 4}, 100, 2);
        for (int i = 0; i < 4; ++i) {
            game.roll();
        }
        CHECK(game.phase() == Phase::Over);
        CHECK(game.round() == 2);
        CHECK(game.winners() == std::vector<int>{0, 1});
        CHECK(countEvents(game, EventType::RoundLimit) == 1);
    }
    SUBCASE("single winner") {
        Board board = luxuryBoard();
        own(board, 3, 1, Building::House);
        Game game = makeGame(2, board, {1, 2, 3, 4, 2, 2, 3, 4}, 100, 2);
        for (int i = 0; i < 4; ++i) {
            game.roll();
        }
        CHECK(game.winners() == std::vector<int>{1});
    }
}

// BAL-01: property counts, so buying is not a loss.
TEST_CASE("The final total is cash plus everything paid for property") {
    Board board = luxuryBoard();
    own(board, 3, 0, Building::None);    // 20
    own(board, 4, 0, Building::House);   // 30
    own(board, 5, 0, Building::Hotel);   // 40
    Game game = makeGame(2, board, {3, 4, 3, 4, 3, 4, 3, 4}, 100, 2);
    CHECK(game.score(0) == 190);
    CHECK(game.score(1) == 100);
    for (int i = 0; i < 4; ++i) {
        game.roll();
    }
    CHECK(game.winners() == std::vector<int>{0});
    CHECK(game.events().back().amount == 190);
}

TEST_CASE("Later players start with more cash") {
    GameConfig config;
    config.players = {{"A", true}, {"B", true}, {"C", true}};
    const Game game(config, luxuryBoard(),
                    std::make_unique<ScriptedRandom>(std::vector<int>{1, 1, 6, 6, 3, 3}));
    REQUIRE(game.turnOrder() == std::vector<int>{1, 2, 0});
    CHECK(game.players()[1].cash == 100);
    CHECK(game.players()[2].cash == 120);
    CHECK(game.players()[0].cash == 140);
    CHECK(countEvents(game, EventType::SeatBonus) == 2);
}

TEST_CASE("A computer player keeps its reserve") {
    for (const int cash : {49, 50}) {  // the property costs 20 and the reserve is 30
        CAPTURE(cash);
        GameConfig config;
        config.players = {{"A", false}, {"B", false}};
        config.startingCash = cash;
        config.seatBonus = 0;
        Game game(config, luxuryBoard(),
                  std::make_unique<ScriptedRandom>(std::vector<int>{6, 6, 1, 1, 1, 2}));
        game.playCpuTurn();
        CHECK(game.board()[3].owner.has_value() == (cash == 50));
    }
}

TEST_CASE("Moves out of order and bad settings are refused") {
    Game game = makeGame(2, luxuryBoard(), {1, 2});
    CHECK_THROWS_AS(game.decide(true), std::logic_error);
    CHECK_THROWS_AS(game.playCpuTurn(), std::logic_error);
    game.roll();
    CHECK_THROWS_AS(game.roll(), std::logic_error);
    CHECK_THROWS_AS(makeGame(1, luxuryBoard(), {}), std::invalid_argument);
    CHECK_THROWS_AS(makeGame(2, luxuryBoard(), {}, 100, 1), std::invalid_argument);
    CHECK_THROWS_AS(makeGame(2, luxuryBoard(), {}, 100, 1001), std::invalid_argument);
}

TEST_SUITE_END();
