#include <doctest.h>

#include <map>

#include "helpers.h"

using namespace florin;

namespace {

// Player 0 owns the first group, squares 1 and 3 (60 florins, 50 per house).
Board firstGroupOwned(int levelOf1 = 0, int levelOf3 = 0) {
    Board board = makeStandardBoard();
    own(board, 1, 0, levelOf1);
    own(board, 3, 0, levelOf3);
    return board;
}

// Rent paid by A for landing on a square owned by B.
int rentPaid(const Board& board, int first, int second) {
    Game game = makeStandardGame(2, board, {first, second});
    game.roll();
    REQUIRE(countEvents(game, EventType::RentPaid) == 1);
    CHECK(game.players()[0].cash + game.players()[1].cash == 3000);
    return game.players()[1].cash - 1500;
}

}  // namespace

TEST_SUITE_BEGIN("engine");

TEST_CASE("The Standard board has the right squares and prices") {
    const Board board = makeStandardBoard();
    REQUIRE(board.size() == 40);
    CHECK(board[0].type == SquareType::Start);
    std::map<SquareType, int> count;
    std::map<int, int> groups;
    int prices = 0;
    for (const Square& square : board) {
        ++count[square.type];
        if (square.isProperty()) {
            ++groups[square.group];
            prices += square.price;
            CHECK(square.maxLevel() == (square.type == SquareType::Street ? 5 : 0));
            CHECK(std::is_sorted(square.rents.begin(), square.rents.end()));
        }
    }
    CHECK(count[SquareType::Street] == 22);
    CHECK(count[SquareType::Gate] == 4);
    CHECK(count[SquareType::Utility] == 2);
    CHECK(count[SquareType::Tax] == 2);
    CHECK(prices == 5690);
    const std::map<int, int> expected{{0, 2}, {1, 3}, {2, 3}, {3, 3}, {4, 3}, {5, 3}, {6, 3}, {7, 2}, {8, 4}, {9, 2}};
    CHECK(groups == expected);
    for (std::size_t i : {5U, 15U, 25U, 35U}) {
        CHECK(board[i].type == SquareType::Gate);
    }
}

TEST_CASE("Every Standard street has the right price and rents") {
    struct Row {
        std::size_t square;
        int group, price, buildPrice;
        std::vector<int> rents;
    };
    const std::vector<Row> rows{
        {1, 0, 60, 50, {2, 10, 30, 90, 160, 250}},           {3, 0, 60, 50, {4, 20, 60, 180, 320, 450}},
        {6, 1, 100, 50, {6, 30, 90, 270, 400, 550}},         {8, 1, 100, 50, {6, 30, 90, 270, 400, 550}},
        {9, 1, 120, 50, {8, 40, 100, 300, 450, 600}},        {11, 2, 140, 100, {10, 50, 150, 450, 625, 750}},
        {13, 2, 140, 100, {10, 50, 150, 450, 625, 750}},     {14, 2, 160, 100, {12, 60, 180, 500, 700, 900}},
        {16, 3, 180, 100, {14, 70, 200, 550, 750, 950}},     {18, 3, 180, 100, {14, 70, 200, 550, 750, 950}},
        {19, 3, 200, 100, {16, 80, 220, 600, 800, 1000}},    {21, 4, 220, 150, {18, 90, 250, 700, 875, 1050}},
        {23, 4, 220, 150, {18, 90, 250, 700, 875, 1050}},    {24, 4, 240, 150, {20, 100, 300, 750, 925, 1100}},
        {26, 5, 260, 150, {22, 110, 330, 800, 975, 1150}},   {27, 5, 260, 150, {22, 110, 330, 800, 975, 1150}},
        {29, 5, 280, 150, {24, 120, 360, 850, 1025, 1200}},  {31, 6, 300, 200, {26, 130, 390, 900, 1100, 1275}},
        {32, 6, 300, 200, {26, 130, 390, 900, 1100, 1275}},  {34, 6, 320, 200, {28, 150, 450, 1000, 1200, 1400}},
        {37, 7, 350, 200, {35, 175, 500, 1100, 1300, 1500}}, {39, 7, 400, 200, {50, 200, 600, 1400, 1700, 2000}}};
    REQUIRE(rows.size() == 22);
    const Board board = makeStandardBoard();
    for (const Row& row : rows) {
        CAPTURE(row.square);
        const Square& square = board[row.square];
        CHECK(square.type == SquareType::Street);
        CHECK(square.group == row.group);
        CHECK(square.price == row.price);
        CHECK(square.buildPrice == row.buildPrice);
        CHECK(square.rents == row.rents);
    }
    CHECK(board[4].price == 200);
    CHECK(board[38].price == 100);
}

TEST_CASE("Rent doubles on empty streets of a full group") {
    Board board = makeStandardBoard();
    own(board, 3, 1, 0);
    CHECK(rentPaid(board, 1, 2) == 4);
    own(board, 1, 1, 0);
    CHECK(rentPaid(board, 1, 2) == 8);
    own(board, 3, 1, 1);
    CHECK(rentPaid(board, 1, 2) == 20);
    own(board, 3, 1, 5);
    CHECK(rentPaid(board, 1, 2) == 450);
}

TEST_CASE("Gate rent grows with the number owned") {
    Board board = makeStandardBoard();
    int expected = 25;
    for (std::size_t gate : {5U, 15U, 25U, 35U}) {
        own(board, gate, 1, 0);
        CHECK(rentPaid(board, 2, 3) == expected);
        expected *= 2;
    }
}

TEST_CASE("Utility rent multiplies the dice") {
    Board board = makeStandardBoard();
    own(board, 12, 1, 0);
    CHECK(rentPaid(board, 6, 6) == 48);
    own(board, 28, 1, 0);
    CHECK(rentPaid(board, 6, 6) == 120);
}

TEST_CASE("Taxes go to the bank") {
    SUBCASE("paid") {
        Game game = makeStandardGame(2, makeStandardBoard(), {1, 3}, 200);
        game.roll();
        CHECK(game.players()[0].cash == 0);
        CHECK_FALSE(game.players()[0].bankrupt);
        CHECK(countEvents(game, EventType::TaxPaid) == 1);
    }
    SUBCASE("not enough money") {
        Game game = makeStandardGame(3, makeStandardBoard(), {1, 3}, 199);
        game.roll();
        CHECK(game.players()[0].bankrupt);
        CHECK(game.players()[1].cash == 199);
        CHECK(game.players()[2].cash == 199);
        CHECK(game.currentPlayer() == 1);
    }
}

TEST_CASE("Building needs the full group and is even") {
    SUBCASE("half a group") {
        Board board = makeStandardBoard();
        own(board, 1, 0, 0);
        Game game = makeStandardGame(2, board, {});
        CHECK(game.buildable().empty());
        CHECK_THROWS_AS(game.build(1), std::logic_error);
    }
    SUBCASE("full group") {
        Game game = makeStandardGame(2, firstGroupOwned(), {});
        CHECK(game.buildable() == std::vector<int>{1, 3});
        game.build(1);
        CHECK(game.players()[0].cash == 1450);
        CHECK(game.buildable() == std::vector<int>{3});
        CHECK_THROWS_AS(game.build(1), std::logic_error);
        game.build(3);
        CHECK(game.buildable() == std::vector<int>{1, 3});
        CHECK(game.currentPlayer() == 0);
        CHECK(game.score(0) == 1500 + 120);
    }
    SUBCASE("a hotel is the last building") {
        Game game = makeStandardGame(2, firstGroupOwned(5, 4), {});
        CHECK(game.buildable() == std::vector<int>{3});
        game.build(3);
        CHECK(game.board()[3].hasHotel());
        CHECK(game.buildable().empty());
    }
    SUBCASE("not enough money") {
        Game game = makeStandardGame(2, firstGroupOwned(), {}, 49);
        CHECK(game.buildable().empty());
    }
    SUBCASE("only the owner, only before rolling") {
        Game game = makeStandardGame(2, firstGroupOwned(), {2, 4});
        game.roll();
        REQUIRE(game.phase() == Phase::AwaitBuy);
        CHECK(game.buildable().empty());
        CHECK_THROWS_AS(game.build(1), std::logic_error);
        game.decide(false);
        CHECK(game.currentPlayer() == 1);
        CHECK(game.buildable().empty());
    }
    SUBCASE("gates and utilities cannot be built on") {
        Board board = makeStandardBoard();
        own(board, 12, 0, 0);
        own(board, 28, 0, 0);
        CHECK(makeStandardGame(2, board, {}).buildable().empty());
    }
}

TEST_CASE("The bank runs out of buildings") {
    SUBCASE("no houses left") {
        Game game = makeStandardGame(2, firstGroupOwned(1, 1), {}, 1500, 2);
        CHECK(game.housesLeft() == 0);
        CHECK(game.buildable().empty());
    }
    SUBCASE("a hotel gives four houses back") {
        Game game = makeStandardGame(2, firstGroupOwned(4, 4), {}, 1500, 8, 1);
        CHECK(game.housesLeft() == 0);
        game.build(1);
        CHECK(game.housesLeft() == 4);
        CHECK(game.hotelsLeft() == 0);
        CHECK(game.buildable().empty());
    }
}

TEST_CASE("Landing on your own street does nothing with the standard rules") {
    Game game = makeStandardGame(2, firstGroupOwned(), {1, 2});
    game.roll();
    CHECK(game.phase() == Phase::AwaitRoll);
    CHECK(game.currentPlayer() == 1);
}

TEST_CASE("The Quick game has no building before rolling") {
    Board board = luxuryBoard();
    own(board, 3, 0, 0);
    Game game = makeGame(2, board, {});
    CHECK(game.buildable().empty());
    CHECK_THROWS_AS(game.build(3), std::logic_error);
}

TEST_SUITE_END();
