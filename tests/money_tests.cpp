#include <doctest.h>

#include "helpers.h"

using namespace florin;

namespace {

int cash(const Game& game, int player) { return game.players()[static_cast<std::size_t>(player)].cash; }
const Square& at(const Game& game, int square) { return game.board()[static_cast<std::size_t>(square)]; }

// A owns the first group, squares 1 and 3 (60 florins, 50 per building).
Board firstGroup(int levelOf1, int levelOf3) {
    Board board = makeStandardBoard();
    own(board, 1, 0, levelOf1);
    own(board, 3, 0, levelOf3);
    return board;
}

}  // namespace

TEST_SUITE_BEGIN("engine");

TEST_CASE("Mortgages") {
    Game game = makeFullGame(2, firstGroup(0, 0), {1, 1}, 100, true);
    CHECK(game.mortgageable() == std::vector<int>{1, 3});
    CHECK(game.score(0) == 220);
    game.mortgage(1);
    CHECK(cash(game, 0) == 130);
    CHECK(game.score(0) == 220);  // the money makes up for it
    CHECK(game.rent(1) == 0);
    CHECK(game.rent(3) == 8);  // still a complete group
    CHECK(game.buildable().empty());
    CHECK(game.mortgageable() == std::vector<int>{3});
    CHECK_THROWS_AS(game.mortgage(1), std::logic_error);
    CHECK_THROWS_AS(game.mortgage(5), std::logic_error);
    CHECK_THROWS_AS(game.mortgage(-1), std::logic_error);
    CHECK(game.redeemable() == std::vector<int>{1});
    game.redeem(1);
    CHECK(cash(game, 0) == 97);  // 30 and 3 interest
    CHECK(game.rent(1) == 4);
    CHECK_THROWS_AS(game.redeem(1), std::logic_error);
}

TEST_CASE("Interest is rounded up") {
    Square square = makeSquare(SquareType::Utility, "U");  // mortgage 75
    CHECK(square.mortgage() == 75);
    CHECK(square.redemption() == 83);
}

TEST_CASE("No rent on a mortgaged property") {
    Board board = makeStandardBoard();
    own(board, 3, 1, 0);
    board[3].mortgaged = true;
    Game game = makeFullGame(2, board, {1, 2}, 1500, true);
    game.roll();
    CHECK(cash(game, 0) == 1500);
    CHECK(countEvents(game, EventType::NoRent) == 1);
    CHECK(game.currentPlayer() == 1);
}

TEST_CASE("Selling buildings") {
    SUBCASE("evenly, for half the price") {
        Game game = makeFullGame(2, firstGroup(2, 1), {}, 100, true);
        CHECK(game.sellable() == std::vector<int>{1});
        CHECK(game.mortgageable().empty());  // buildings must go first
        CHECK_THROWS_AS(game.sellBuilding(3), std::logic_error);
        game.sellBuilding(1);
        CHECK(cash(game, 0) == 125);
        CHECK(game.sellable() == std::vector<int>{1, 3});
    }
    SUBCASE("a hotel becomes four houses") {
        Game game = makeFullGame(2, firstGroup(5, 5), {}, 100, true);
        CHECK(game.salePrice(1) == 25);
        game.sellBuilding(1);
        CHECK(at(game, 1).level == 4);
        CHECK(cash(game, 0) == 125);
    }
    SUBCASE("too few houses in the bank: the whole group is sold") {
        Game game = makeFullGame(2, firstGroup(5, 5), {}, 100, true, 3);
        CHECK(game.salePrice(1) == 250);
        game.sellBuilding(1);
        CHECK(at(game, 1).level == 0);
        CHECK(at(game, 3).level == 0);
        CHECK(cash(game, 0) == 350);
    }
}

TEST_CASE("A player short of money sells or mortgages and pays") {
    // A lands on the Tithe (200) with 150 florins.
    Game game = makeFullGame(2, firstGroup(1, 1), {1, 3}, 150, true);
    game.roll();
    REQUIRE(game.phase() == Phase::AwaitPayment);
    CHECK(game.debt().amount == 200);
    CHECK(game.debt().creditor == -1);
    CHECK(game.actor() == 0);
    CHECK_THROWS_AS(game.roll(), std::logic_error);
    CHECK_THROWS_AS(game.build(1), std::logic_error);
    CHECK_THROWS_AS(game.redeem(1), std::logic_error);
    CHECK_THROWS_AS(game.propose({0, 1, {1}, {}, 0}), std::logic_error);
    SUBCASE("step by step") {
        game.sellBuilding(1);
        CHECK(game.phase() == Phase::AwaitPayment);
        game.sellBuilding(3);  // now exactly 200
        CHECK(cash(game, 0) == 0);
        CHECK_FALSE(game.players()[0].bankrupt);
        CHECK(game.currentPlayer() == 1);
        CHECK(game.phase() == Phase::AwaitRoll);
    }
    SUBCASE("chosen for the player") {
        game.raiseMoney();
        CHECK(countEvents(game, EventType::TaxPaid) == 1);
        CHECK(game.currentPlayer() == 1);
        CHECK_THROWS_AS(game.raiseMoney(), std::logic_error);
    }
}

TEST_CASE("After the third failed roll the fine can be raised, and then the player moves") {
    Board board = makeStandardBoard();
    own(board, 1, 0, 0);
    own(board, 39, 0, 0);
    // A: 3 + 4 to Fortune, card 12 is the arrest. B visits the prison and Piazza.
    Game game = makeFullGame(2, board, {3, 4, 12, 4, 6, 1, 2, 4, 6, 1, 2, 4, 5, 4, 6}, 20, true);
    game.roll();
    REQUIRE(game.players()[0].prisonTurn == 1);
    game.roll();
    game.roll();
    game.roll();
    game.roll();
    game.roll();  // B to square 29, which it cannot afford
    while (game.phase() == Phase::AwaitBid) {
        game.pass();
    }
    REQUIRE(game.currentPlayer() == 0);
    REQUIRE(game.players()[0].prisonTurn == 3);
    game.roll();
    REQUIRE(game.phase() == Phase::AwaitPayment);
    game.mortgage(1);  // 20 + 30 pays the fine exactly
    CHECK(game.players()[0].prisonTurn == 0);
    CHECK(game.players()[0].position == 20);
    CHECK(cash(game, 0) == 0);
}

TEST_CASE("A bankrupt player's property goes to the creditor") {
    Board board = firstGroup(1, 0);
    own(board, 5, 0, 0);
    board[5].mortgaged = true;
    own(board, 9, 1, 5);  // hotel, rent 600
    own(board, 6, 1, 4);
    own(board, 8, 1, 4);
    Game game = makeFullGame(3, board, {4, 5}, 100, true);
    game.roll();
    CHECK(game.players()[0].bankrupt);
    CHECK(countEvents(game, EventType::MustRaise) == 0);  // selling everything was not enough
    CHECK(cash(game, 1) == 100 + 100 + 25);
    CHECK(at(game, 1).owner == 1);
    CHECK(at(game, 1).level == 0);
    CHECK(at(game, 5).owner == 1);
    CHECK(at(game, 5).mortgaged);
    CHECK(game.currentPlayer() == 1);
}

TEST_CASE("The bank auctions what it gets from a bankrupt player") {
    Board board = makeStandardBoard();
    own(board, 1, 0, 0);
    own(board, 3, 0, 0);
    board[1].mortgaged = true;
    Game game = makeFullGame(3, board, {1, 3}, 100, true);  // Tithe: 200, only 130 possible
    game.roll();
    CHECK(game.players()[0].bankrupt);
    REQUIRE(game.phase() == Phase::AwaitBid);
    CHECK(game.auction().square == 1);
    CHECK_FALSE(at(game, 1).mortgaged);
    CHECK(game.actor() == 1);
    game.bid(20);
    game.pass();
    CHECK(at(game, 1).owner == 1);
    REQUIRE(game.phase() == Phase::AwaitBid);
    CHECK(game.auction().square == 3);
    game.pass();
    game.pass();
    CHECK_FALSE(at(game, 3).owner);
    CHECK(game.phase() == Phase::AwaitRoll);
    CHECK(game.currentPlayer() == 1);
}

TEST_CASE("No auction when the game ends with the bankruptcy") {
    Board board = makeStandardBoard();
    own(board, 1, 0, 0);
    Game game = makeFullGame(2, board, {1, 3}, 100, true);
    game.roll();
    CHECK(game.phase() == Phase::Over);
    CHECK(game.winners() == std::vector<int>{1});
}

TEST_CASE("Prison cards can be traded") {
    // A draws the prison card (index 10) at Fortune, then B and A move on.
    Game game = makeFullGame(2, makeStandardBoard(), {3, 4, 10, 4, 6}, 1500, true);
    game.roll();
    game.roll();
    REQUIRE(game.players()[0].prisonCards.size() == 1);
    CHECK_THROWS_AS(game.propose({0, 1, {}, {}, -40, 2, 0}), std::logic_error);
    CHECK_THROWS_AS(game.propose({0, 1, {}, {}, 0, 0, 1}), std::logic_error);
    CHECK_THROWS_AS(game.propose({0, 1, {}, {}, 0, -1, 0}), std::logic_error);
    game.propose({0, 1, {}, {}, -40, 1, 0});
    game.answer(true);
    CHECK(game.players()[0].prisonCards.empty());
    CHECK(game.players()[1].prisonCards.size() == 1);
    CHECK(cash(game, 0) == 1540);
}

TEST_CASE("The Quick game has no mortgages") {
    Board board = luxuryBoard();
    own(board, 3, 0, 1);
    Game game = makeGame(2, board, {});
    CHECK(game.mortgageable().empty());
    CHECK(game.sellable().empty());
    CHECK_THROWS_AS(game.mortgage(3), std::logic_error);
}

TEST_SUITE_END();
