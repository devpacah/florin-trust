#include <doctest.h>
#include <httplib.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>

#include "json.h"
#include "web_server.h"

using namespace florin;

namespace {

// A real server on a free port, stopped at the end of the test.
struct Running {
    explicit Running(Logger logger = Logger{}) : server(std::move(logger), 5) {
        port = server.bind(0).value_or(0);
        REQUIRE(port > 0);
        thread = std::thread([this] { server.run(); });
    }
    ~Running() {
        server.stop();
        thread.join();
    }
    httplib::Result post(const std::string& path, const httplib::Params& params) {
        httplib::Client client("127.0.0.1", port);
        return client.Post(path, httplib::Headers{{"X-Florin-Trust", "1"}}, params);
    }
    WebServer server;
    int port = 0;
    std::thread thread;
};

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::string versionOf(const std::string& body) {
    const std::string key = "\"version\":";
    const std::size_t start = body.find(key) + key.size();
    return body.substr(start, body.find(',', start) - start);
}

}  // namespace

TEST_SUITE_BEGIN("web");

TEST_CASE("Text is escaped for JSON") { CHECK(jsonString("a\"b\\c\n") == "\"a\\\"b\\\\c\\u000a\""); }

TEST_CASE("The page and its files are served") {
    Running app;
    httplib::Client client("127.0.0.1", app.port);
    for (const char* path : {"/", "/style.css", "/app.js", "/api/state"}) {
        CAPTURE(path);
        const auto response = client.Get(path);
        REQUIRE(response);
        CHECK(response->status == 200);
        CHECK_FALSE(response->body.empty());
    }
}

TEST_CASE("Two programs never share a port") {
    int port = 0;
    {
        Running app;
        port = app.port;
        CHECK(WebServer::runningAt(port));
        WebServer second(Logger{}, 5);
        CHECK_FALSE(second.bind(port));
        CHECK(second.bind(0).value_or(port) != port);
    }
    CHECK_FALSE(WebServer::runningAt(port));
    WebServer next(Logger{}, 5);
    CHECK(next.bind(port) == port);  // free again at once
}

TEST_CASE("Requests from other sites are refused") {
    Running app;
    httplib::Client client("127.0.0.1", app.port);
    const auto noHeader = client.Post(
        "/api/new",
        httplib::Params{{"mode", "play"}, {"players", "4"}, {"board", "quick"}, {"level", "normal"}, {"rounds", "10"}});
    REQUIRE(noHeader);
    CHECK(noHeader->status == 403);
    const auto otherHost = client.Get("/api/state", httplib::Headers{{"Host", "example.com"}});
    REQUIRE(otherHost);
    CHECK(otherHost->status == 403);
}

TEST_CASE("House rules can be chosen and are checked") {
    Running app;
    const auto start = [&app](const std::string& board, const std::string& cash, const std::string& auctions) {
        auto response = app.post("/api/new", {{"mode", "play"},
                                              {"rounds", "10"},
                                              {"players", "4"},
                                              {"board", board},
                                              {"level", "normal"},
                                              {"cash", cash},
                                              {"auctions", auctions}});
        REQUIRE(response);
        return std::move(*response);
    };
    for (const char* cash : {"9", "10001", "-100", "12.5", "lots"}) {
        CAPTURE(cash);
        CHECK(start("quick", cash, "on").status == 400);
    }
    CHECK(start("quick", "100", "maybe").status == 400);
    const auto rule = [&app](const std::string& board, const std::string& key, const std::string& value) {
        auto response = app.post("/api/new", {{"mode", "play"},
                                              {"rounds", "10"},
                                              {"players", "4"},
                                              {"board", board},
                                              {"level", "normal"},
                                              {key, value}});
        REQUIRE(response);
        return std::move(*response);
    };
    for (const char* key : {"pot", "trading", "doubleStart"}) {
        CAPTURE(key);
        CHECK(rule("standard", key, "yes").status == 400);
        CHECK(rule("standard", key, "on").status == 200);
        CHECK(rule("standard", key, "off").status == 200);
        CHECK(rule("quick", key, "on").status == (std::string(key) == "doubleStart" ? 200 : 400));
    }
    CHECK(contains(rule("standard", "pot", "on").body, "\"trading\":true,\"doubleStart\":false,\"pot\":0"));
    CHECK(contains(rule("standard", "trading", "off").body, "\"trading\":false,\"doubleStart\":false,\"pot\":null"));
    CHECK(contains(start("standard", "", "").body, "\"startingCash\":1500,\"auctions\":true"));
    CHECK(contains(start("quick", "", "").body, "\"startingCash\":100,\"auctions\":false"));
    CHECK(contains(start("standard", "10000", "off").body, "\"startingCash\":10000,\"auctions\":false"));
    CHECK(contains(start("quick", "10", "on").body, "\"startingCash\":10,\"auctions\":true"));
}

// BUG-12.
TEST_CASE("The number of rounds must be a whole number from 2 to 1000") {
    Running app;
    for (const char* rounds : {"", "1", "1001", "-5", "2.9", "3abc", "3 9", "99999999999"}) {
        CAPTURE(rounds);
        const auto response =
            app.post("/api/new",
                     {{"mode", "play"}, {"players", "4"}, {"board", "quick"}, {"level", "normal"}, {"rounds", rounds}});
        REQUIRE(response);
        CHECK(response->status == 400);
    }
    for (const char* rounds : {"2", "1000"}) {
        const auto response =
            app.post("/api/new",
                     {{"mode", "play"}, {"players", "4"}, {"board", "quick"}, {"level", "normal"}, {"rounds", rounds}});
        REQUIRE(response);
        CHECK(response->status == 200);
    }
}

TEST_CASE("Players, name and game code are checked") {
    Running app;
    const auto start = [&app](const std::string& players, const std::string& name, const std::string& code) {
        auto response = app.post("/api/new", {{"mode", "play"},
                                              {"rounds", "10"},
                                              {"players", players},
                                              {"board", "quick"},
                                              {"level", "normal"},
                                              {"name1", name},
                                              {"code", code}});
        REQUIRE(response);
        return std::move(*response);
    };
    for (const char* players : {"", "1", "7", "two"}) {
        CHECK(start(players, "Ada", "").status == 400);
    }
    CHECK(start("4", "seventeen letters", "").status == 400);
    CHECK(start("4", "line\nbreak", "").status == 400);
    CHECK(start("4", "Ada", "-1").status == 400);
    CHECK(start("4", "Ada", "4294967296").status == 400);

    CHECK(contains(start("2", "  Ada  ", "").body, "\"name\":\"Ada\""));
    CHECK(contains(start("2", "", "").body, "\"name\":\"You\""));
    CHECK(start("6", "\xC3\x88\xC3\x88\xC3\x88\xC3\x88\xC3\x88\xC3\x88\xC3\x88\xC3\x88\xC3\x88", "").status == 200);

    const std::string first = start("3", "Ada", "123").body;
    const std::string second = start("3", "Ada", "123").body;
    CHECK(contains(first, "\"code\":123,"));
    CHECK(first.substr(first.find("\"phase\"")) == second.substr(second.find("\"phase\"")));
}

TEST_CASE("Several people can play, also with empty names") {
    Running app;
    const auto start = [&app](const std::string& first, const std::string& second, const std::string& players) {
        auto response = app.post("/api/new", {{"mode", "play"},
                                              {"rounds", "10"},
                                              {"players", players},
                                              {"board", "quick"},
                                              {"level", "normal"},
                                              {"name1", first},
                                              {"name2", second},
                                              {"name3", ""}});
        REQUIRE(response);
        return std::move(*response);
    };
    const std::string body = start("", "", "4").body;
    for (const char* name : {"Player 1", "Player 2", "Player 3", "CPU 1"}) {
        CAPTURE(name);
        CHECK(contains(body, "\"name\":\"" + std::string(name) + "\""));
    }
    CHECK(start("Ada", "Ada", "4").status == 400);
    CHECK(start("Ada", "Bob", "2").status == 400);
    CHECK(start("Ada", "Bob", "3").status == 200);
}

TEST_CASE("Board and level are checked, and both boards are sent") {
    Running app;
    const auto start = [&app](const std::string& board, const std::string& level) {
        auto response = app.post(
            "/api/new", {{"mode", "play"}, {"rounds", "10"}, {"players", "4"}, {"board", board}, {"level", level}});
        REQUIRE(response);
        return std::move(*response);
    };
    CHECK(start("", "normal").status == 400);
    CHECK(start("huge", "normal").status == 400);
    CHECK(start("quick", "").status == 400);
    CHECK(contains(start("quick", "easy").body, "\"mode\":\"quick\""));
    const std::string standard = start("standard", "hard").body;
    CHECK(contains(standard, "\"mode\":\"standard\""));
    CHECK(contains(standard, "Regent Hall"));
    CHECK(contains(standard, "\"buildable\":[]"));

    // Building without a full group is refused, whoever's turn it is.
    const auto build = app.post("/api/build", {{"version", versionOf(standard)}, {"square", "1"}});
    REQUIRE(build);
    CHECK(build->status == 400);
}

// A person who tries everything: declines, bids, trades and leaves the prison.
TEST_CASE("A Standard game can be played over HTTP") {
    Running app;
    auto response = app.post("/api/new", {{"mode", "play"},
                                          {"rounds", "60"},
                                          {"players", "3"},
                                          {"board", "standard"},
                                          {"level", "hard"},
                                          {"code", "11"}});
    REQUIRE(response);
    std::string body = response->body;
    const auto has = [&body](const std::string& part) { return contains(body, part); };
    const auto send = [&](const std::string& path, httplib::Params params) {
        params.emplace("version", versionOf(body));
        const auto result = app.post(path, params);
        REQUIRE(result);
        if (result->status == 200) {
            body = result->body;
        }
        return result->status;
    };
    int bids = 0;
    int offers = 0;
    int step = 0;
    bool checkedTrade = false;
    for (; step < 5000 && !has("\"phase\":\"over\"") && !has("\"bankrupt\":true,"); ++step) {
        if (!has("\"actor\":0,")) {
            REQUIRE(send("/api/cpu", {}) == 200);
        } else if (has("\"phase\":\"bid\"")) {
            CHECK(send("/api/bid", {{"amount", "1"}}) == 400);
            CHECK(send("/api/bid", {{"amount", "ten"}}) == 400);
            const std::size_t at = body.find("\"minimum\":") + 10;
            const std::string minimum = body.substr(at, body.find('}', at) - at);
            CHECK(send("/api/bid", {{"amount", "10 20"}}) == 400);
            CHECK(send("/api/bid", {{"amount", "10\n20"}}) == 400);
            REQUIRE((minimum.size() > 2 ? send("/api/pass", {}) : send("/api/bid", {{"amount", minimum}})) == 200);
            ++bids;
        } else if (has("\"phase\":\"trade\"")) {
            CHECK(send("/api/answer", {{"choice", "maybe"}}) == 400);
            REQUIRE(send("/api/answer", {{"choice", "no"}}) == 200);
            ++offers;
        } else if (has("\"phase\":\"pay\"")) {
            REQUIRE(send("/api/raise", {}) == 200);
        } else if (has("\"phase\":\"buy\"")) {
            REQUIRE(send("/api/decide", {{"choice", step % 2 == 0 ? "yes" : "no"}}) == 200);
        } else {
            if (!checkedTrade) {
                CHECK(send("/api/trade", {{"to", "1"}, {"give", ""}, {"take", ""}, {"cash", "0"}}) == 400);
                CHECK(send("/api/trade", {{"to", "1"}, {"give", "1,x"}, {"take", ""}, {"cash", "0"}}) == 400);
                CHECK(send("/api/trade", {{"to", ""}, {"give", "1"}, {"take", ""}, {"cash", "0"}}) == 400);
                CHECK(send("/api/prison", {{"how", "fine"}}) == 400);
                CHECK(send("/api/prison", {{"how", "dig"}}) == 400);
                checkedTrade = true;
            }
            REQUIRE(send("/api/roll", {}) == 200);
        }
    }
    CHECK(step < 5000);
    CHECK(bids > 0);
    MESSAGE("steps ", step, ", bids ", bids, ", offers received ", offers);
}

TEST_CASE("A repeated click does not move twice") {
    Running app;
    const auto started = app.post(
        "/api/new", {{"mode", "watch"}, {"players", "4"}, {"board", "quick"}, {"level", "normal"}, {"rounds", "10"}});
    REQUIRE(started);
    const std::string version = versionOf(started->body);
    const auto first = app.post("/api/cpu", {{"version", version}});
    REQUIRE(first);
    CHECK(first->status == 200);
    const auto repeated = app.post("/api/cpu", {{"version", version}});
    REQUIRE(repeated);
    CHECK(repeated->status == 409);
    CHECK(repeated->body == first->body);
    const auto notHuman = app.post("/api/roll", {{"version", versionOf(first->body)}});
    REQUIRE(notHuman);
    CHECK(notHuman->status == 400);
}

// BUG-13: every event is in the log exactly once.
TEST_CASE("A whole game over HTTP is written to the log") {
    const std::string path = "florin-test.log";
    {
        Running app{Logger(path)};
        auto response =
            app.post("/api/new",
                     {{"mode", "watch"}, {"players", "4"}, {"board", "quick"}, {"level", "normal"}, {"rounds", "3"}});
        REQUIRE(response);
        while (!contains(response->body, "\"phase\":\"over\"")) {
            response = app.post("/api/cpu", {{"version", versionOf(response->body)}});
            REQUIRE(response);
            REQUIRE(response->status == 200);
        }
    }
    std::stringstream text;
    text << std::ifstream(path).rdbuf();
    std::remove(path.c_str());
    int moves = 0;
    int rounds = 0;
    for (std::string line; std::getline(text, line);) {
        moves += contains(line, "and moved to") ? 1 : 0;
        rounds += line.rfind("Round ", 0) == 0 ? 1 : 0;
    }
    CHECK(rounds == 3);
    CHECK(moves == 12);
    CHECK(contains(text.str(), "The last round is over."));
}

// BUG-10.
TEST_CASE("A log that cannot be written is reported") { CHECK_FALSE(Logger("no-such-folder/x/y.log").ready()); }

TEST_SUITE_END();
