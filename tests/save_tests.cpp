#include <doctest.h>
#include <httplib.h>

#include <fstream>
#include <thread>

#include "moves.h"
#include "saves.h"
#include "web_server.h"

using namespace florin;

namespace {

namespace fs = std::filesystem;

struct TemporaryFolder {
    explicit TemporaryFolder(const std::string& name) : path(fs::temp_directory_path() / name) { fs::remove_all(path); }
    ~TemporaryFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    fs::path path;
};

GameSettings settingsFor(Mode mode, std::uint32_t seed) {
    GameSettings settings;
    settings.mode = mode;
    settings.name = "Ada B";
    settings.players = 2 + static_cast<int>(seed % 5);
    settings.level = Level::Hard;
    return settings;
}

// Plays like a person who buys everything and never bids or trades.
void playSteps(Session& session, int steps) {
    for (; steps > 0 && session.game().phase() != Phase::Over; --steps) {
        const Game& game = session.game();
        if (!game.players()[static_cast<std::size_t>(game.actor())].human) {
            session.play("cpu");
            continue;
        }
        switch (game.phase()) {
            case Phase::AwaitRoll: {
                const std::vector<int> open = game.buildable();
                session.play(open.empty() ? "roll" : "build " + std::to_string(open.front()));
                break;
            }
            case Phase::AwaitBid: session.play("pass"); break;
            case Phase::AwaitTrade: session.play("answer yes"); break;
            case Phase::AwaitPayment: session.play("raise"); break;
            default: session.play("decide yes");
        }
    }
}

std::string withoutVersion(const std::string& json) { return json.substr(json.find("\"code\"")); }

}  // namespace

TEST_SUITE_BEGIN("saves");

TEST_CASE("A loaded game continues exactly like the original") {
    for (const Mode mode : {Mode::Quick, Mode::Standard}) {
        for (std::uint32_t seed = 0; seed < 60; ++seed) {
            CAPTURE(seed);
            Session original{Logger{}};
            original.start(settingsFor(mode, seed), seed);
            playSteps(original, static_cast<int>(seed) * 5);
            if (original.game().phase() == Phase::Over) {
                CHECK_THROWS_AS(original.save(), std::runtime_error);
                continue;
            }
            const auto saved = fromText(toText(original.save()));
            REQUIRE(saved);
            Session copy{Logger{}};
            copy.load(*saved);
            REQUIRE(withoutVersion(copy.json()) == withoutVersion(original.json()));
            playSteps(original, 150);
            playSteps(copy, 150);
            REQUIRE(withoutVersion(copy.json()) == withoutVersion(original.json()));
        }
    }
}

TEST_CASE("Damaged and changed saved games are refused") {
    Session session{Logger{}};
    session.start(settingsFor(Mode::Standard, 3), 3);
    playSteps(session, 60);
    const std::string text = toText(session.save());
    const std::string before = session.json();

    // Cut off anywhere, except for the last line break.
    for (std::size_t length = 0; length + 1 < text.size(); length += 7) {
        CAPTURE(length);
        CHECK_FALSE(fromText(text.substr(0, length)));
    }
    const auto changed = [&text](const std::string& from, const std::string& to) {
        std::string copy = text;
        const std::size_t at = copy.find(from);
        REQUIRE(at != std::string::npos);
        return copy.replace(at, from.size(), to);
    };
    CHECK_FALSE(fromText(changed("florin-trust-save 1", "florin-trust-save 2")));
    CHECK_FALSE(fromText(changed("board standard", "board round")));
    CHECK_FALSE(fromText(changed("moves ", "moves 9")));
    CHECK_FALSE(fromText("not a saved game"));

    // Complete files with other contents: the rules or the fingerprint refuse them.
    const auto refused = [&](const std::string& from, const std::string& to) {
        const auto saved = fromText(changed(from, to));
        REQUIRE(saved);
        CHECK_THROWS_AS(session.load(*saved), std::runtime_error);
    };
    refused("code 3", "code 4");
    refused("players 5", "players 4");
    refused("players 5", "players 99");
    refused("rounds 50", "rounds 0");
    refused("level hard", "level easy");
    refused("\ncpu\n", "\nbuild 39\n");
    refused("\ncpu\n", "\ngive me money\n");
    refused("\nfingerprint ", "\nfingerprint 1");
    CHECK(session.json() == before);  // the current game is untouched
}

TEST_CASE("The folder of saved games") {
    const TemporaryFolder folder("florin-trust-save-test");
    const SaveFolder saves(folder.path);
    CHECK(saves.list().empty());

    Session session{Logger{}};
    session.start(settingsFor(Mode::Quick, 1), 1);
    SavedGame game = session.save();
    game.savedAt = 100;
    CHECK(saves.writeNew(game) == "1");
    game.savedAt = 200;
    CHECK(saves.writeNew(game) == "2");
    game.savedAt = 50;
    saves.write("auto", game);
    std::ofstream(folder.path / "3.save") << "damaged";
    std::ofstream(folder.path / "notes.txt") << "not ours";

    const auto entries = saves.list();
    REQUIRE(entries.size() == 3);
    CHECK(entries[0].id == "auto");
    CHECK(entries[1].id == "2");
    CHECK(entries[2].id == "1");
    CHECK(saves.read("2").settings.name == "Ada B");
    CHECK_THROWS_AS(saves.read("3"), std::runtime_error);
    CHECK_THROWS_AS(saves.read("4"), std::runtime_error);
    CHECK(saves.writeNew(game) == "4");  // the damaged file is kept

    for (const char* id : {"", "..", "../1", "1/../2", "01", "0", "-1", "1.save", "/etc/passwd", "notes.txt"}) {
        CAPTURE(id);
        CHECK_THROWS_AS(saves.read(id), std::runtime_error);
        CHECK_THROWS_AS(saves.remove(id), std::runtime_error);
    }
    saves.remove("1");
    CHECK(saves.list().size() == 3);
    CHECK(fs::exists(folder.path / "notes.txt"));
}

TEST_CASE("Saving without a usable folder is reported") {
    Session session{Logger{}};
    session.start(settingsFor(Mode::Quick, 1), 1);
    CHECK_THROWS_AS(SaveFolder({}).writeNew(session.save()), std::runtime_error);
    CHECK(SaveFolder({}).list().empty());

    const TemporaryFolder folder("florin-trust-save-blocked");
    std::ofstream(folder.path) << "a file, not a folder";
    CHECK_THROWS_AS(SaveFolder(folder.path / "inside").writeNew(session.save()), std::runtime_error);
}

TEST_CASE("Saving, loading and deleting over HTTP") {
    const TemporaryFolder folder("florin-trust-save-web");
    const auto contains = [](const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; };
    std::string saved;
    const auto run = [&](const auto& action) {
        WebServer server(Logger{}, 5, folder.path);
        const int port = server.bind(0).value_or(0);
        REQUIRE(port > 0);
        std::thread thread([&server] { server.run(); });
        httplib::Client client("127.0.0.1", port);
        action([&client](const std::string& path, const httplib::Params& params) {
            const auto response = client.Post(path, httplib::Headers{{"X-Florin-Trust", "1"}}, params);
            return response ? std::to_string(response->status) + response->body : std::string("no answer");
        }, [&client](const std::string& path) {
            const auto response = client.Get(path);
            return response ? response->body : std::string("no answer");
        });
        server.stop();
        thread.join();
    };
    run([&](const auto& post, const auto& get) {
        CHECK(get("/api/saves") == "[]");
        CHECK(post("/api/save", {}).substr(0, 3) == "400");  // no game yet
        const std::string game = post("/api/new", {{"mode", "watch"}, {"players", "3"}, {"rounds", "30"}, {"board", "standard"}, {"level", "easy"}});
        const std::size_t at = game.find("\"version\":") + 10;
        CHECK(post("/api/cpu", {{"version", game.substr(at, game.find(',', at) - at)}}).substr(0, 3) == "200");
        CHECK(contains(get("/api/saves"), "\"id\":\"auto\""));
        CHECK(contains(post("/api/save", {}), "\"id\":\"1\""));
        saved = withoutVersion(get("/api/state"));
    });
    // The program was closed and opened again.
    run([&](const auto& post, const auto& get) {
        CHECK(get("/api/state") == "{\"phase\":\"none\"}");
        CHECK(post("/api/load", {{"id", "7"}}).substr(0, 3) == "400");
        for (const char* id : {"1", "auto"}) {
            CHECK(post("/api/load", {{"id", id}}).substr(0, 3) == "200");
            CHECK(withoutVersion(get("/api/state")) == saved);
        }
        CHECK_FALSE(contains(post("/api/delete-save", {{"id", "1"}}), "\"id\":\"1\""));
        CHECK(post("/api/delete-save", {{"id", "../auto"}}).substr(0, 3) == "400");
    });
}

TEST_CASE("Moves as text are checked") {
    Session session{Logger{}};
    CHECK_THROWS_AS(session.play("roll"), std::logic_error);
    GameSettings settings = settingsFor(Mode::Standard, 0);
    session.start(settings, 0);
    while (!session.game().players()[static_cast<std::size_t>(session.game().actor())].human) {
        session.play("cpu");
    }
    const std::string before = session.json();
    for (const char* move : {"", " ", "roll ", " roll", "roll 1", "Roll", "cpu", "build", "build x", "build 1 2", "bid 10",
                             "answer yes", "trade 1 1 - 0 0", "trade 1 1,, - 0 0 0", "trade 1 - - x 0 0", "prison dig"}) {
        CAPTURE(move);
        CHECK_THROWS_AS(session.play(move), std::logic_error);
    }
    CHECK(session.json() == before);
}

TEST_SUITE_END();
