#include <doctest.h>

#include <algorithm>

#include "helpers.h"
#include "json.h"
#include "saves.h"
#include "statistics.h"

using namespace florin;

namespace {

GameSettings settingsWith(std::vector<std::string> people, int players, Mode mode = Mode::Standard) {
    GameSettings settings;
    settings.mode = mode;
    settings.people = std::move(people);
    settings.players = players;
    settings.rounds = 100;
    settings.level = Level::Hard;
    return settings;
}

// Every person accepts what is offered and rolls.
void playToTheEnd(Session& session) {
    while (session.game().phase() != Phase::Over) {
        const Game& game = session.game();
        if (!game.players()[static_cast<std::size_t>(game.actor())].human) {
            session.play("cpu");
            continue;
        }
        switch (game.phase()) {
            case Phase::AwaitBid: session.play("pass"); break;
            case Phase::AwaitTrade: session.play("answer yes"); break;
            case Phase::AwaitPayment: session.play("raise"); break;
            case Phase::AwaitRoll: session.play("roll"); break;
            default: session.play("decide yes");
        }
    }
}

}  // namespace

TEST_SUITE_BEGIN("people");

TEST_CASE("Names of the people playing") {
    const auto names = [](const GameSettings& settings) {
        std::vector<std::string> result;
        for (const PlayerSetup& player : makeConfig(settings).players) {
            result.push_back(player.name + (player.human ? "" : "*"));
        }
        return result;
    };
    using Names = std::vector<std::string>;
    CHECK(names(settingsWith({}, 2)) == Names{"CPU 1*", "CPU 2*"});
    CHECK(names(settingsWith({""}, 2)) == Names{"You", "CPU 1*"});
    CHECK(names(settingsWith({"", " Ada ", " "}, 4)) == Names{"Player 1", "Ada", "Player 3", "CPU 1*"});
    CHECK(names(settingsWith({"A", "B", "C", "D", "E", "F"}, 6)).size() == 6);

    CHECK_THROWS_AS(makeConfig(settingsWith({"A", "B", "C"}, 2)), std::invalid_argument);
    CHECK_THROWS_AS(makeConfig(settingsWith({"Ada", "Ada "}, 4)), std::invalid_argument);
    CHECK_THROWS_AS(makeConfig(settingsWith({"CPU 1"}, 4)), std::invalid_argument);
    CHECK_THROWS_AS(makeConfig(settingsWith({"Player 2", ""}, 4)), std::invalid_argument);
}

TEST_CASE("Games with several people reach the end and can be saved") {
    for (std::uint32_t seed = 0; seed < 40; ++seed) {
        CAPTURE(seed);
        const int people = 2 + static_cast<int>(seed % 5);
        std::vector<std::string> names;
        for (int i = 0; i < people; ++i) {
            names.push_back("P" + std::to_string(i));
        }
        Session session{Logger{}};
        session.start(settingsWith(names, 6, seed % 2 == 0 ? Mode::Standard : Mode::Quick), seed);
        const auto saved = fromText(toText(session.save()));
        REQUIRE(saved);
        CHECK(saved->settings.people == names);
        Session copy{Logger{}};
        copy.load(*saved);
        playToTheEnd(session);
        CHECK_FALSE(session.game().winners().empty());
    }
}

TEST_CASE("One person can trade with another") {
    Session session{Logger{}};
    session.start(settingsWith({"Ada", "Bob"}, 2), 4);
    // Buy until both own something.
    const auto owned = [&session](int id) {
        const Board& board = session.game().board();
        const auto it = std::find_if(board.begin(), board.end(), [id](const Square& s) { return s.owner == id; });
        return it == board.end() ? -1 : static_cast<int>(it - board.begin());
    };
    for (int i = 0; i < 200 && (owned(0) < 0 || owned(1) < 0 || session.game().phase() != Phase::AwaitRoll); ++i) {
        session.play(session.game().phase() == Phase::AwaitRoll ? "roll" : "decide yes");
    }
    const int from = session.game().currentPlayer();
    const int to = 1 - from;
    const int give = owned(from);
    const int take = owned(to);
    session.play("trade " + std::to_string(to) + " " + std::to_string(give) + " " + std::to_string(take) + " 0 0 0");
    CHECK(session.game().actor() == to);
    session.play("answer yes");
    CHECK(session.game().board()[static_cast<std::size_t>(give)].owner == to);
    CHECK(session.game().board()[static_cast<std::size_t>(take)].owner == from);
    CHECK(session.game().actor() == from);
}

// Written by version 0.5, which knew only one person.
TEST_CASE("Saved games of version 0.5 can still be loaded") {
    Session session{Logger{}};
    session.start(settingsWith({"Ada"}, 3), 12);
    std::string text = toText(session.save());
    const auto replace = [&text](const std::string& from, const std::string& to) {
        REQUIRE(text.find(from) != std::string::npos);
        text.replace(text.find(from), from.size(), to);
    };
    replace("florin-trust-save 4", "florin-trust-save 1");
    replace("cash 1500\nauctions on\ndouble-start off\ntrading on\npot off\n", "");
    replace("people 1", "human 1");
    REQUIRE(fromText(text));
    CHECK(fromText(text)->settings.people == std::vector<std::string>{"Ada"});
    replace("human 1\nname Ada", "human 0\nname ");
    REQUIRE(fromText(text));
    CHECK(fromText(text)->settings.people.empty());
    replace("human 0", "human 7");
    CHECK_FALSE(fromText(text));
}

TEST_CASE("House rules change only what they say") {
    GameSettings settings = settingsWith({}, 4, Mode::Quick);
    CHECK(makeConfig(settings).startingCash == 100);
    CHECK(makeConfig(settings).seatBonus == 20);
    CHECK_FALSE(makeConfig(settings).auctions);
    settings.startingCash = 50;
    settings.auctions = true;
    CHECK(makeConfig(settings).startingCash == 50);
    CHECK(makeConfig(settings).seatBonus == 10);
    CHECK(makeConfig(settings).auctions);
    CHECK_FALSE(makeConfig(settings).trading);
    settings.mode = Mode::Standard;
    settings.auctions = false;
    CHECK(makeConfig(settings).seatBonus == 0);
    CHECK_FALSE(makeConfig(settings).auctions);
    CHECK(makeConfig(settings).trading);
    CHECK_FALSE(makeConfig(settings).pot);
    settings.pot = true;
    settings.trading = false;
    settings.doubleStart = true;
    CHECK(makeConfig(settings).pot);
    CHECK(makeConfig(settings).doubleStart);
    CHECK_FALSE(makeConfig(settings).trading);
    settings.mode = Mode::Quick;
    CHECK_THROWS_AS(makeConfig(settings), std::invalid_argument);
    settings.pot = false;
    CHECK(makeConfig(settings).doubleStart);
    settings.startingCash = 9;
    CHECK_THROWS_AS(makeConfig(settings), std::invalid_argument);
}

TEST_CASE("Statistics of a short game") {
    // A buys 3, and B lands on it.
    Game game = makeGame(2, luxuryBoard(), {1, 2, 1, 2}, 100, 2);
    game.roll();
    game.decide(true);
    game.roll();  // B pays 20
    const Statistics now = statistics(game);
    CHECK(now.players[0].rentReceived == 20);
    CHECK(now.players[0].properties == 1);
    CHECK(now.players[1].rentPaid == 20);
    CHECK(now.mostVisited == 3);
    CHECK(now.visits == 2);
    CHECK(now.bestEarner == 3);
    CHECK(now.earned == 20);
    CHECK(now.highestRent.amount == 20);
    CHECK(now.highestRent.player == 1);
    CHECK(now.highestRent.other == 0);
    CHECK(game.totals() == std::vector<std::vector<int>>{{100, 100}, {120, 80}});
}

TEST_CASE("Statistics fit the result of whole games") {
    for (const Mode mode : {Mode::Quick, Mode::Standard}) {
        for (std::uint32_t seed = 0; seed < 100; ++seed) {
            CAPTURE(seed);
            Session session{Logger{}};
            session.start(settingsWith({}, 4, mode), seed);
            CHECK(session.json().find("\"statistics\"") == std::string::npos);
            playToTheEnd(session);
            const Game& game = session.game();
            const Statistics all = statistics(game);
            REQUIRE(game.totals().size() == static_cast<std::size_t>(game.round()) + 1);
            int received = 0;
            int paid = 0;
            for (std::size_t id = 0; id < 4; ++id) {
                received += all.players[id].rentReceived;
                paid += all.players[id].rentPaid;
                CHECK(game.totals().back()[id] == game.score(static_cast<int>(id)));
                CHECK((all.players[id].bankruptIn > 0) == game.players()[id].bankrupt);
            }
            CHECK(received == paid);
            CHECK(all.highestRent.amount <= received);
            CHECK(all.earned <= received);
            CHECK(session.json().find("\"statistics\"") != std::string::npos);
        }
    }
}

TEST_SUITE_END();
