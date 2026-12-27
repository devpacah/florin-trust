#include <doctest.h>

#include <algorithm>
#include <numeric>

#include "event_text.h"
#include "helpers.h"
#include "session.h"

using namespace florin;

namespace {

int cash(const Game& game, int player) { return game.players()[static_cast<std::size_t>(player)].cash; }
const Player& player(const Game& game, int id) { return game.players()[static_cast<std::size_t>(id)]; }

int cardIndex(int deck, CardAction action, int value = 0) {
    const std::vector<Card>& all = cards(deck);
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].action == action && (value == 0 || all[i].value == value)) {
            return static_cast<int>(i);
        }
    }
    FAIL("no such card");
    return -1;
}

// A rolls 3 + 4 to Fortune and draws this card. `more` are the numbers after it.
Game drawFortune(int card, Board board = makeStandardBoard(), int money = 1500, std::vector<int> more = {},
                 int players = 2) {
    std::vector<int> rolls{3, 4, card};
    rolls.insert(rolls.end(), more.begin(), more.end());
    Game game = makeFullGame(players, std::move(board), rolls, money);
    game.roll();
    return game;
}

}  // namespace

TEST_SUITE_BEGIN("engine");

TEST_CASE("A property that is not bought is auctioned") {
    Game game = makeFullGame(3, makeStandardBoard(), {1, 2});
    game.roll();
    game.decide(false);
    REQUIRE(game.phase() == Phase::AwaitBid);
    CHECK(game.currentPlayer() == 0);
    CHECK(game.actor() == 1);  // the next player starts
    CHECK(game.minimumBid() == 10);

    SUBCASE("the highest bidder pays the bid") {
        CHECK_THROWS_AS(game.bid(9), std::logic_error);
        CHECK_THROWS_AS(game.bid(1501), std::logic_error);
        CHECK_THROWS_AS(game.roll(), std::logic_error);
        game.bid(10);
        CHECK(game.actor() == 2);
        CHECK_THROWS_AS(game.bid(19), std::logic_error);
        game.pass();
        CHECK(game.actor() == 0);  // the player who did not buy may bid
        game.bid(35);
        CHECK(game.actor() == 1);
        game.pass();
        CHECK(game.board()[3].owner == 0);
        CHECK(cash(game, 0) == 1465);
        CHECK(cash(game, 1) == 1500);
        CHECK(game.phase() == Phase::AwaitRoll);
        CHECK(game.currentPlayer() == 1);
        CHECK_THROWS_AS(game.bid(50), std::logic_error);
        CHECK_THROWS_AS(game.pass(), std::logic_error);
    }
    SUBCASE("nobody bids") {
        game.pass();
        game.pass();
        game.pass();
        CHECK_FALSE(game.board()[3].owner);
        CHECK(countEvents(game, EventType::AuctionUnsold) == 1);
        CHECK(game.currentPlayer() == 1);
    }
    SUBCASE("a player who cannot raise is out") {
        game.bid(1500);
        CHECK(game.board()[3].owner == 1);
        CHECK(cash(game, 1) == 0);
    }
}

TEST_CASE("Not enough money to buy also starts an auction") {
    Game game = makeFullGame(2, makeStandardBoard(), {1, 2}, 59);
    game.roll();
    CHECK(countEvents(game, EventType::CannotAfford) == 1);
    CHECK(game.phase() == Phase::AwaitBid);

    Game poor = makeFullGame(2, makeStandardBoard(), {1, 2}, 9);
    poor.roll();
    CHECK(countEvents(poor, EventType::AuctionUnsold) == 1);
    CHECK(poor.currentPlayer() == 1);
}

TEST_CASE("Trades move properties and money") {
    Board board = makeStandardBoard();
    own(board, 1, 0, 0);
    own(board, 5, 0, 0);
    own(board, 3, 1, 0);
    Game game = makeFullGame(3, board, {1, 2});

    SUBCASE("accepted") {
        game.propose({0, 1, {5}, {3}, 100});
        CHECK(game.phase() == Phase::AwaitTrade);
        CHECK(game.actor() == 1);
        CHECK_THROWS_AS(game.roll(), std::logic_error);
        game.answer(true);
        CHECK(game.board()[3].owner == 0);
        CHECK(game.board()[5].owner == 1);
        CHECK(cash(game, 0) == 1400);
        CHECK(cash(game, 1) == 1600);
        CHECK(game.actor() == 0);
        CHECK(game.buildable() == std::vector<int>{1, 3});  // the group is complete now
    }
    SUBCASE("the other player pays") {
        game.propose({0, 1, {5}, {}, -250});
        game.answer(true);
        CHECK(cash(game, 0) == 1750);
        CHECK(cash(game, 1) == 1250);
    }
    SUBCASE("refused") {
        game.propose({0, 1, {5}, {3}, 100});
        game.answer(false);
        CHECK(game.board()[3].owner == 1);
        CHECK(cash(game, 0) == 1500);
        CHECK(game.phase() == Phase::AwaitRoll);
        CHECK(game.currentPlayer() == 0);
        CHECK_THROWS_AS(game.answer(true), std::logic_error);
    }
    SUBCASE("impossible trades") {
        const std::vector<Trade> impossible{{1, 0, {3}, {}, 0},                            // not B's turn
                                            {0, 0, {1}, {}, 0},                            // with oneself
                                            {0, 3, {1}, {}, 0},                            // no such player
                                            {0, -1, {1}, {}, 0},   {0, 1, {}, {}, 50},     // only money
                                            {0, 1, {3}, {}, 0},                            // not A's
                                            {0, 1, {}, {1}, 0},                            // not B's
                                            {0, 1, {}, {6}, 0},                            // free
                                            {0, 1, {0}, {}, 0},                            // not a property
                                            {0, 1, {40}, {}, 0},                           // not on the board
                                            {0, 1, {-1}, {}, 0},   {0, 1, {1, 1}, {}, 0},  // twice
                                            {0, 1, {1}, {}, 1501},                         // too much money
                                            {0, 1, {1}, {}, -1501}};
        for (const Trade& trade : impossible) {
            CHECK_THROWS_AS(game.propose(trade), std::logic_error);
        }
        CHECK(game.phase() == Phase::AwaitRoll);
    }
}

TEST_CASE("Streets with buildings in their group cannot be traded") {
    Board board = makeStandardBoard();
    own(board, 1, 0, 1);
    own(board, 3, 0, 0);
    Game game = makeFullGame(2, board, {});
    CHECK_FALSE(game.tradable(1));
    CHECK_FALSE(game.tradable(3));
    CHECK_THROWS_AS(game.propose({0, 1, {3}, {}, -10}), std::logic_error);
}

TEST_CASE("A double gives another roll") {
    SUBCASE("after an ordinary move") {
        Game game = makeFullGame(2, makeStandardBoard(), {2, 2});
        game.roll();
        CHECK(game.currentPlayer() == 0);
        CHECK(game.phase() == Phase::AwaitRoll);
        CHECK(countEvents(game, EventType::ExtraRoll) == 1);
    }
    SUBCASE("after an auction won by someone else") {
        Game game = makeFullGame(2, makeStandardBoard(), {3, 3});
        game.roll();
        game.decide(false);
        game.bid(10);
        game.pass();
        CHECK(game.board()[6].owner == 1);
        CHECK(game.currentPlayer() == 0);
    }
    SUBCASE("not after going bankrupt") {
        Game game = makeFullGame(3, makeStandardBoard(), {2, 2}, 50);
        game.roll();
        CHECK(player(game, 0).bankrupt);
        CHECK(game.currentPlayer() == 1);
    }
    SUBCASE("the third in a row leads to prison") {
        // Tithe (4), a visit to the prison (10), then a third double.
        Game game = makeFullGame(2, makeStandardBoard(), {2, 2, 3, 3, 5, 5});
        game.roll();
        game.roll();
        CHECK(player(game, 0).position == 10);
        CHECK(player(game, 0).prisonTurn == 0);  // only visiting
        game.roll();
        CHECK(player(game, 0).position == 10);
        CHECK(player(game, 0).prisonTurn == 1);
        CHECK(countEvents(game, EventType::ThirdDouble) == 1);
        CHECK(game.currentPlayer() == 1);
    }
}

TEST_CASE("Prison") {
    // A draws the arrest card, B rolls to the prison square as a visitor.
    const int arrestCard = cardIndex(fortuneDeck, CardAction::Arrest);
    const auto start = [arrestCard](std::vector<int> more, int money = 1500) {
        std::vector<int> numbers{4, 6};
        numbers.insert(numbers.end(), more.begin(), more.end());
        return drawFortune(arrestCard, makeStandardBoard(), money, numbers);
    };
    SUBCASE("no start bonus and no more moves on the way there") {
        Game game = start({});
        CHECK(player(game, 0).position == 10);
        CHECK(player(game, 0).prisonTurn == 1);
        CHECK(cash(game, 0) == 1500);
        CHECK(game.currentPlayer() == 1);
    }
    SUBCASE("paying the fine") {
        Game game = start({4, 6});
        CHECK_THROWS_AS(game.leavePrison(false), std::logic_error);  // B is free
        game.roll();
        CHECK_THROWS_AS(game.leavePrison(true), std::logic_error);  // no card
        game.leavePrison(false);
        CHECK(cash(game, 0) == 1450);
        CHECK(player(game, 0).prisonTurn == 0);
        game.roll();
        CHECK(player(game, 0).position == 20);
    }
    SUBCASE("a double leaves without another roll") {
        Game game = start({5, 5});
        game.roll();
        game.roll();
        CHECK(player(game, 0).position == 20);
        CHECK(cash(game, 0) == 1500);
        CHECK(game.currentPlayer() == 1);
    }
    SUBCASE("three failed rolls, then the fine and the move") {
        Game game = start({1, 2, 4, 6, 1, 2, 5, 5, 6, 4, 4, 6});
        game.roll();  // B visits the prison
        game.roll();  // A fails
        CHECK(player(game, 0).prisonTurn == 2);
        CHECK(player(game, 0).position == 10);
        game.roll();  // B to Piazza
        game.roll();  // A fails
        CHECK(player(game, 0).prisonTurn == 3);
        game.roll();  // B rolls 5 + 5 to Arrest
        CHECK(player(game, 1).prisonTurn == 1);
        CHECK(game.currentPlayer() == 0);
        game.roll();  // A fails, pays and moves 10
        CHECK(player(game, 0).prisonTurn == 0);
        CHECK(player(game, 0).position == 20);
        CHECK(cash(game, 0) == 1450);
    }
}

TEST_CASE("Rent is collected while in prison") {
    Board board = makeStandardBoard();
    own(board, 1, 0, 0);
    own(board, 3, 0, 0);
    Game game = drawFortune(cardIndex(fortuneDeck, CardAction::Arrest), board, 1500, {1, 2});
    game.roll();
    CHECK(cash(game, 0) == 1508);
}

TEST_CASE("Both decks have 16 cards that make sense") {
    const Board board = makeStandardBoard();
    for (int deck : {fortuneDeck, councilDeck}) {
        CHECK(cards(deck).size() == 16);
        int prison = 0;
        for (const Card& card : cards(deck)) {
            CAPTURE(card.text);
            CHECK_FALSE(card.text.empty());
            prison += card.action == CardAction::PrisonCard ? 1 : 0;
            if (card.action == CardAction::MoveTo) {
                const Square& target = board[static_cast<std::size_t>(card.value)];
                const bool named = card.text.find(card.value == 0 ? "the start" : target.name) != std::string::npos;
                CHECK(named);
            } else if (card.value > 0 && card.action != CardAction::MoveBack) {
                CHECK(card.text.find(std::to_string(card.value) + " florins") != std::string::npos);
            }
        }
        CHECK(prison == 1);
    }
}

TEST_CASE("Cards that move the player") {
    SUBCASE("to the start") {
        const Game game = drawFortune(0);
        CHECK(player(game, 0).position == 0);
        CHECK(cash(game, 0) == 1700);
    }
    SUBCASE("ahead, then the square counts") {
        const Game game = drawFortune(cardIndex(fortuneDeck, CardAction::MoveTo, 24));
        CHECK(player(game, 0).position == 24);
        CHECK(cash(game, 0) == 1500);
        CHECK(game.phase() == Phase::AwaitBuy);
        CHECK(game.decisionPrice() == 240);
    }
    SUBCASE("past the start") {
        const Game game = drawFortune(cardIndex(fortuneDeck, CardAction::MoveTo, 5));
        CHECK(player(game, 0).position == 5);
        CHECK(cash(game, 0) == 1700);
    }
    SUBCASE("back three squares to the Tithe, without a start bonus") {
        const Game game = drawFortune(cardIndex(fortuneDeck, CardAction::MoveBack));
        CHECK(player(game, 0).position == 4);
        CHECK(cash(game, 0) == 1300);
    }
    SUBCASE("to the next gate for double rent") {
        Board board = makeStandardBoard();
        own(board, 15, 1, 0);
        own(board, 25, 1, 0);
        const Game game = drawFortune(cardIndex(fortuneDeck, CardAction::NextGate), board);
        CHECK(player(game, 0).position == 15);
        CHECK(cash(game, 0) == 1400);
        CHECK(cash(game, 1) == 1600);
    }
    SUBCASE("to the next utility for ten times the dice") {
        Board board = makeStandardBoard();
        own(board, 12, 1, 0);
        const Game game = drawFortune(cardIndex(fortuneDeck, CardAction::NextUtility), board);
        CHECK(player(game, 0).position == 12);
        CHECK(cash(game, 0) == 1430);
    }
}

TEST_CASE("Cards about money") {
    SUBCASE("receive and pay") {
        CHECK(cash(drawFortune(cardIndex(fortuneDeck, CardAction::Receive, 150)), 0) == 1650);
        CHECK(cash(drawFortune(cardIndex(fortuneDeck, CardAction::Pay, 15)), 0) == 1485);
    }
    SUBCASE("pay every player") {
        const Game game = drawFortune(cardIndex(fortuneDeck, CardAction::PayEach), makeStandardBoard(), 1500, {}, 4);
        CHECK(cash(game, 0) == 1350);
        CHECK(cash(game, 3) == 1550);
    }
    SUBCASE("pay every player without enough money") {
        const Game game = drawFortune(cardIndex(fortuneDeck, CardAction::PayEach), makeStandardBoard(), 70, {}, 4);
        CHECK(player(game, 0).bankrupt);
        CHECK(cash(game, 1) == 120);
        CHECK(cash(game, 2) == 90);
        CHECK(cash(game, 3) == 70);
        CHECK(countEvents(game, EventType::Bankrupt) == 1);
    }
    SUBCASE("collect from every player") {
        Game game = makeFullGame(3, makeStandardBoard(), {1, 1, cardIndex(councilDeck, CardAction::CollectEach)}, 4);
        game.roll();
        CHECK(cash(game, 0) == 12);  // both others had only 4
        CHECK(cash(game, 1) == 0);
        CHECK_FALSE(player(game, 1).bankrupt);
    }
    SUBCASE("repairs") {
        Board board = makeStandardBoard();
        own(board, 1, 0, 5);
        own(board, 3, 0, 4);
        CHECK(cash(drawFortune(cardIndex(fortuneDeck, CardAction::Repairs), board), 0) == 1300);
        const Game none = drawFortune(cardIndex(fortuneDeck, CardAction::Repairs));
        CHECK(cash(none, 0) == 1500);
        CHECK(countEvents(none, EventType::Paid) == 0);
    }
}

TEST_CASE("The prison card is kept, used once and missing from the deck meanwhile") {
    const int prisonCard = cardIndex(fortuneDeck, CardAction::PrisonCard);
    // B draws from the 15 cards left: the arrest card, which comes later, has moved up one place.
    const int arrest = cardIndex(fortuneDeck, CardAction::Arrest) - 1;
    Game game = drawFortune(prisonCard, makeStandardBoard(), 1500, {3, 4, arrest, 1, 2});
    CHECK(player(game, 0).prisonCards.size() == 1);
    game.roll();
    CHECK(player(game, 1).prisonTurn == 1);
    CHECK_THROWS_AS(game.leavePrison(true), std::logic_error);  // A is not in prison
}

TEST_CASE("Using the prison card") {
    // A keeps the card at Fortune (7), then rolls three doubles and goes to prison:
    // 7 + 2 = 9 (free), 9 + 4 = 13 (free), third double.
    Game game = drawFortune(cardIndex(fortuneDeck, CardAction::PrisonCard), makeStandardBoard(), 1500,
                            {4, 6, 1, 1, 2, 2, 5, 5, 4, 6, 1, 2});
    const auto declineAll = [&game] {
        game.decide(false);
        game.pass();
        game.pass();
    };
    game.roll();  // B visits the prison
    game.roll();
    declineAll();
    game.roll();
    declineAll();
    game.roll();
    REQUIRE(player(game, 0).prisonTurn == 1);
    game.roll();  // B to Piazza
    game.leavePrison(true);
    CHECK(player(game, 0).prisonTurn == 0);
    CHECK(player(game, 0).prisonCards.empty());
    CHECK(cash(game, 0) == 1500);
    game.roll();
    CHECK(player(game, 0).position == 13);
}

TEST_CASE("Computers answer a person's offer sensibly") {
    Board board = makeStandardBoard();
    own(board, 1, 0, 0);
    own(board, 39, 1, 0);
    GameConfig config;
    config.startingCash = 1500;
    config.buildOnLanding = false;
    config.seatBonus = 0;
    config.trading = true;
    config.players = {{"A", true, {}}, {"B", false, cpuStyle(Mode::Standard, Level::Hard)}};
    const auto answerTo = [&](int money) {
        Game game(config, board, std::make_unique<ScriptedRandom>(std::vector<int>{6, 6, 1, 1}));
        game.propose({0, 1, {}, {39}, money});
        CHECK_THROWS_AS(game.roll(), std::logic_error);
        game.playCpuTurn();
        CHECK(game.currentPlayer() == 0);
        return countEvents(game, EventType::TradeAccepted) == 1;
    };
    CHECK_FALSE(answerTo(0));
    CHECK_FALSE(answerTo(300));
    CHECK(answerTo(1000));
}

TEST_SUITE_END();

TEST_SUITE_BEGIN("random-moves");

// Random legal and illegal moves by human players. Nothing may break the rules.
TEST_CASE("The pot on the Piazza") {
    GameConfig config;
    config.startingCash = 1500;
    config.startBonus = 200;
    config.seatBonus = 0;
    config.buildOnLanding = false;
    config.prison = true;
    config.pot = true;
    config.players = {{"A", true}, {"B", true}};
    // After the turn order: A pays the Tithe, B visits the prison, A too, then B and A reach the Piazza.
    std::vector<int> rolls{6, 6, 5, 6, 1, 3, 4, 6, 1, 5, 4, 6, 4, 6};
    Game game(config, makeStandardBoard(), std::make_unique<ScriptedRandom>(rolls));
    game.roll();
    CHECK(game.pot() == 200);
    CHECK(cash(game, 0) == 1300);
    game.roll();
    game.roll();
    game.roll();
    CHECK(game.board()[20].name == "Piazza");
    CHECK(cash(game, 1) == 1700);
    CHECK(game.pot() == 0);
    const auto taken = std::find_if(game.events().begin(), game.events().end(),
                                    [](const Event& e) { return e.type == EventType::PotCollected; });
    REQUIRE(taken != game.events().end());
    CHECK(describe(game, *taken) == "B took 200 florins from the pot on Piazza.");
    game.roll();
    CHECK(cash(game, 0) == 1300);
    CHECK(countEvents(game, EventType::PotCollected) == 1);
}

TEST_CASE("Random moves never break the game") {
    int trades = 0;
    int auctions = 0;
    int arrests = 0;
    int finished = 0;
    int raised = 0;
    for (std::uint32_t seed = 0; seed < 150; ++seed) {
        CAPTURE(seed);
        SeededRandom pick(seed + 5000);
        const int count = 2 + static_cast<int>(seed % 5);
        GameConfig config = makeConfig([count] {
            GameSettings settings;
            settings.mode = Mode::Standard;
            settings.people.clear();
            settings.players = count;
            return settings;
        }());
        for (PlayerSetup& setup : config.players) {
            setup.human = true;
        }
        Game game(config, makeStandardBoard(), std::make_unique<SeededRandom>(seed));
        // Mostly properties of this player, sometimes any square.
        const auto squares = [&pick, &game](int owner) {
            std::vector<int> result;
            for (int i = 0; i < 40; ++i) {
                const bool theirs = game.board()[static_cast<std::size_t>(i)].owner == owner && game.tradable(i);
                if (pick.between(0, 99) < (theirs ? 25 : 0)) {
                    result.push_back(i);
                }
            }
            if (pick.between(0, 9) == 0) {
                result.push_back(pick.between(-1, 40));
            }
            return result;
        };
        // Usually an allowed square, sometimes any.
        const auto choose = [&pick](const std::vector<int>& allowed) {
            return allowed.empty() || pick.between(0, 9) == 0
                       ? pick.between(-1, 40)
                       : allowed[static_cast<std::size_t>(pick.between(0, static_cast<int>(allowed.size()) - 1))];
        };
        for (int step = 0; step < 4000 && game.phase() != Phase::Over; ++step) {
            const std::size_t events = game.events().size();
            try {
                switch (pick.between(0, 13)) {
                    case 0:
                    case 1: game.roll(); break;
                    case 2:
                    case 3: game.decide(pick.between(0, 2) > 0); break;
                    case 4: game.bid(game.minimumBid() + pick.between(-5, 60)); break;
                    case 5: game.pass(); break;
                    case 6: {
                        const int to = pick.between(-1, count);
                        const int cards = pick.between(0, 5) == 0 ? 1 : 0;
                        const Trade trade{game.currentPlayer(),    to,    squares(game.currentPlayer()), squares(to),
                                          pick.between(-300, 300), cards, pick.between(-1, 0) * cards};
                        game.propose(trade);
                        break;
                    }
                    case 7: game.answer(pick.between(0, 1) == 1); break;
                    case 9: game.mortgage(choose(game.mortgageable())); break;
                    case 10: game.sellBuilding(choose(game.sellable())); break;
                    case 11: game.redeem(choose(game.redeemable())); break;
                    case 12: game.raiseMoney(); break;
                    case 8: game.leavePrison(pick.between(0, 1) == 1); break;
                    default: game.build(choose(game.buildable()));
                }
            } catch (const std::logic_error&) {
                REQUIRE(game.events().size() == events);  // a refused move changes nothing
            }
            bool valid = game.phase() == Phase::Over || !player(game, game.actor()).bankrupt;
            for (const Player& p : game.players()) {
                valid = valid && p.cash >= 0;
                valid = valid && (p.prisonTurn == 0 || (p.position == 10 && p.prisonTurn <= 3 && !p.bankrupt));
            }
            for (const Square& square : game.board()) {
                valid = valid && (!square.owner || !player(game, *square.owner).bankrupt);
                valid = valid && (square.level == 0 || game.ownsGroup(*square.owner, square.group));
                valid = valid && (!square.mortgaged || (square.owner && square.level == 0));
            }
            valid = valid && game.housesLeft() >= 0 && game.hotelsLeft() >= 0;
            valid = valid && (game.phase() != Phase::AwaitPayment || cash(game, game.actor()) < game.debt().amount);
            REQUIRE(valid);
        }
        trades += countEvents(game, EventType::TradeAccepted);
        auctions += countEvents(game, EventType::AuctionWon);
        raised += countEvents(game, EventType::MustRaise);
        arrests += countEvents(game, EventType::Arrested);
        finished += game.phase() == Phase::Over ? 1 : 0;
    }
    CHECK(trades > 200);
    CHECK(auctions > 500);
    CHECK(arrests > 100);
    CHECK(finished > 50);
    CHECK(raised > 20);
    MESSAGE("raised ", raised, ", trades ", trades, ", auctions ", auctions, ", arrests ", arrests, ", finished ",
            finished);
}

TEST_SUITE_END();
