#include "web_server.h"

#include <httplib.h>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#include "json.h"
#include "saves.h"
#include "session.h"
#include "web_files.h"

namespace florin {
namespace {

constexpr const char* address = "127.0.0.1";

// The whole text must be a number: "3abc" and "2.9" are refused.
template <typename Number>
std::optional<Number> parseNumber(const std::string& text) {
    Number value{};
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc() || result.ptr != end) {
        return std::nullopt;
    }
    return value;
}

void sendJson(httplib::Response& response, int status, const std::string& body) {
    response.status = status;
    response.set_content(body, "application/json");
}

void sendError(httplib::Response& response, int status, const std::string& message) {
    sendJson(response, status, "{\"error\":" + jsonString(message) + "}");
}

// Who plays, for the list of saved games.
std::string people(const GameSettings& settings) {
    std::string result;
    for (const PlayerSetup& player : makeConfig(settings).players) {
        if (player.human) {
            result += (result.empty() ? "" : ", ") + player.name;
        }
    }
    return result.empty() ? "Computers only" : result;
}

}  // namespace

struct WebServer::Impl {
    // The text of a move, made from the values of a request.
    using Move = std::function<std::string(const httplib::Request&)>;

    Impl(Logger logger, std::optional<std::uint32_t> fixedSeed, std::filesystem::path savePath)
        : session(std::move(logger)), saves(std::move(savePath)), seed(fixedSeed) {}

    void addRoutes();
    void addMove(const std::string& path, const Move& action);
    void play(const httplib::Request& request, httplib::Response& response, const Move& action);
    void startGame(const httplib::Request& request, httplib::Response& response);
    void addSaveRoutes();
    void autosave();
    std::string savesJson() const;

    httplib::Server server;
    std::mutex mutex;
    Session session;
    SaveFolder saves;
    int savedRound = 0;
    bool saveProblem = false;
    std::optional<std::uint32_t> seed;
    int port = 0;
};

void WebServer::Impl::addRoutes() {
    // Other web sites must not be able to reach the game through the browser, so
    // the address must be ours and every change needs a header they cannot send.
    server.set_pre_routing_handler([this](const httplib::Request& request, httplib::Response& response) {
        const std::string host = request.get_header_value("Host");
        const std::string suffix = ":" + std::to_string(port);
        const bool ours = host == address + suffix || host == "localhost" + suffix;
        if (!ours || (request.method != "GET" && !request.has_header("X-Florin-Trust"))) {
            sendError(response, 403, "Request refused.");
            return httplib::Server::HandlerResponse::Handled;
        }
        response.set_header("Cache-Control", "no-store");
        response.set_header("Content-Security-Policy",
                            "default-src 'self'; img-src 'self' data:; frame-ancestors 'none'");
        response.set_header("X-Content-Type-Options", "nosniff");
        return httplib::Server::HandlerResponse::Unhandled;
    });

    const auto page = [this](const std::string& path, std::string (*content)(), const std::string& type) {
        server.Get(path, [content, type](const httplib::Request&, httplib::Response& response) {
            response.set_content(content(), type);
        });
    };
    page("/", indexHtml, "text/html; charset=utf-8");
    page("/style.css", styleCss, "text/css; charset=utf-8");
    page("/app.js", appJs, "text/javascript; charset=utf-8");

    server.Get("/api/state", [this](const httplib::Request&, httplib::Response& response) {
        const std::lock_guard<std::mutex> lock(mutex);
        sendJson(response, 200, session.json());
    });
    server.Post("/api/new",
                [this](const httplib::Request& request, httplib::Response& response) { startGame(request, response); });
    server.Post("/api/quit", [this](const httplib::Request&, httplib::Response& response) {
        sendJson(response, 200, "{\"phase\":\"closed\"}");
        server.stop();
    });

    const auto fixed = [this](const std::string& path, const std::string& move) {
        addMove(path, [move](const httplib::Request&) { return move; });
    };
    fixed("/api/roll", "roll");
    fixed("/api/pass", "pass");
    fixed("/api/raise", "raise");
    fixed("/api/cpu", "cpu");
    const auto withValue = [this](const std::string& path, const std::string& move, const std::string& key) {
        addMove(path,
                [move, key](const httplib::Request& request) { return move + " " + request.get_param_value(key); });
    };
    withValue("/api/decide", "decide", "choice");
    withValue("/api/answer", "answer", "choice");
    withValue("/api/bid", "bid", "amount");
    withValue("/api/prison", "prison", "how");
    for (const char* move : {"build", "sell", "mortgage", "redeem"}) {
        withValue(std::string("/api/") + move, move, "square");
    }
    addMove("/api/trade", [](const httplib::Request& request) {
        std::string move = "trade";
        for (const char* key : {"to", "give", "take", "cash", "giveCards", "takeCards"}) {
            const std::string value = request.get_param_value(key);
            move += " " + (value.empty() ? "-" : value);
        }
        return move;
    });
    addSaveRoutes();
}

void WebServer::Impl::addSaveRoutes() {
    // Runs an action on the saved games and answers with its result.
    const auto route = [this](const std::string& path,
                              const std::function<std::string(const httplib::Request&)>& action) {
        server.Post(path, [this, action](const httplib::Request& request, httplib::Response& response) {
            const std::lock_guard<std::mutex> lock(mutex);
            try {
                sendJson(response, 200, action(request));
            } catch (const std::runtime_error& error) {
                sendError(response, 400, error.what());
            }
        });
    };
    server.Get("/api/saves", [this](const httplib::Request&, httplib::Response& response) {
        const std::lock_guard<std::mutex> lock(mutex);
        sendJson(response, 200, savesJson());
    });
    route("/api/save", [this](const httplib::Request&) {
        saves.writeNew(session.save());
        return savesJson();
    });
    route("/api/load", [this](const httplib::Request& request) {
        session.load(saves.read(request.get_param_value("id")));
        savedRound = session.game().round();
        return session.json();
    });
    route("/api/delete-save", [this](const httplib::Request& request) {
        saves.remove(request.get_param_value("id"));
        return savesJson();
    });
}

std::string WebServer::Impl::savesJson() const {
    std::string out = "[";
    for (const SaveFolder::Entry& entry : saves.list()) {
        const GameSettings& settings = entry.game.settings;
        out += (out.size() > 1 ? "," : "") + std::string("{\"id\":") + jsonString(entry.id) +
               ",\"name\":" + jsonString(people(settings)) + ",\"board\":" + jsonString(name(settings.mode)) +
               ",\"players\":" + std::to_string(settings.players) + ",\"level\":" + jsonString(name(settings.level)) +
               ",\"round\":" + std::to_string(entry.game.round) + ",\"rounds\":" + std::to_string(settings.rounds) +
               ",\"savedAt\":" + std::to_string(entry.game.savedAt) + "}";
    }
    return out + "]";
}

// Saves before every decision of a person and at least once per round. A finished
// game needs no save. A full disk must not stop the game.
void WebServer::Impl::autosave() {
    if (!saves.enabled()) {
        return;
    }
    const Game& game = session.game();
    try {
        if (game.phase() == Phase::Over) {
            saves.remove("auto");
        } else if (game.players()[static_cast<std::size_t>(game.actor())].human || game.round() != savedRound) {
            saves.write("auto", session.save());
            savedRound = game.round();
        }
    } catch (const std::runtime_error& error) {
        if (!saveProblem) {
            std::cerr << "Warning: automatic saving does not work. " << error.what() << '\n';
        }
        saveProblem = true;
    }
}

void WebServer::Impl::addMove(const std::string& path, const Move& action) {
    server.Post(path, [this, action](const httplib::Request& request, httplib::Response& response) {
        play(request, response, action);
    });
}

void WebServer::Impl::play(const httplib::Request& request, httplib::Response& response, const Move& action) {
    const std::lock_guard<std::mutex> lock(mutex);
    // A double click or a second tab sends an old version. Reply with the
    // current state instead of moving twice.
    if (parseNumber<long>(request.get_param_value("version")) != session.version()) {
        sendJson(response, 409, session.json());
        return;
    }
    try {
        session.play(action(request));
        autosave();
        sendJson(response, 200, session.json());
    } catch (const std::logic_error& error) {
        sendError(response, 400, error.what());
    }
}

void WebServer::Impl::startGame(const httplib::Request& request, httplib::Response& response) {
    const std::lock_guard<std::mutex> lock(mutex);
    const std::string mode = request.get_param_value("mode");
    const auto rounds = parseNumber<int>(request.get_param_value("rounds"));
    const auto players = parseNumber<int>(request.get_param_value("players"));
    if ((mode != "play" && mode != "watch") || !rounds || !players) {
        sendError(response, 400, "Choose a game type and whole numbers of players and rounds.");
        return;
    }
    const std::string board = request.get_param_value("board");
    const std::string level = request.get_param_value("level");
    if (!modeNamed(board) || !levelNamed(level)) {
        sendError(response, 400, "Choose a board and a computer level.");
        return;
    }
    // House rules. Without them, the usual rules of the board apply.
    const std::string cashText = request.get_param_value("cash");
    const auto cash = parseNumber<int>(cashText);
    bool valid = cashText.empty() || cash;
    const auto choice = [&request, &valid](const char* key) {
        const std::string text = request.get_param_value(key);
        const auto on = isOn(text);
        valid = valid && (text.empty() || on);
        return on;
    };
    const auto auctions = choice("auctions");
    const auto doubleStart = choice("doubleStart");
    const auto trading = choice("trading");
    const auto pot = choice("pot");
    if (!valid) {
        sendError(response, 400, "The starting money must be a whole number, and the other house rules on or off.");
        return;
    }
    // A game code repeats an earlier board and its dice.
    const std::string codeText = request.get_param_value("code");
    const auto code = codeText.empty() ? std::optional<std::uint32_t>(seed ? *seed : std::random_device{}())
                                       : parseNumber<std::uint32_t>(codeText);
    if (!code) {
        sendError(response, 400, "The game code must be a whole number from 0 to 4294967295.");
        return;
    }
    try {
        GameSettings settings;
        settings.mode = *modeNamed(board);
        settings.people.clear();
        if (mode == "play") {
            // name1, name2 ... because the server library drops repeated equal values.
            settings.people.push_back(request.get_param_value("name1"));
            for (int i = 2; request.has_param("name" + std::to_string(i)); ++i) {
                settings.people.push_back(request.get_param_value("name" + std::to_string(i)));
            }
        }
        settings.players = *players;
        settings.rounds = *rounds;
        settings.level = *levelNamed(level);
        settings.startingCash = cash;
        settings.auctions = auctions;
        settings.doubleStart = doubleStart.value_or(false);
        settings.trading = trading;
        settings.pot = pot.value_or(false);
        session.start(settings, *code);
        savedRound = 0;
        sendJson(response, 200, session.json());
    } catch (const std::invalid_argument& error) {
        sendError(response, 400, error.what());
    }
}

WebServer::WebServer(Logger logger, std::optional<std::uint32_t> seed, std::filesystem::path saves)
    : impl_(std::make_unique<Impl>(std::move(logger), seed, std::move(saves))) {
    impl_->addRoutes();
    // The library would let a second program share the port, and the browser
    // would then reach either of the two games.
    impl_->server.set_socket_options([](socket_t socket) {
#if defined(_WIN32)
        httplib::set_socket_opt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
        httplib::set_socket_opt(socket, SOL_SOCKET, SO_REUSEADDR, 1);  // no wait after a quick restart
#endif
    });
}

WebServer::~WebServer() = default;

bool WebServer::runningAt(int port) {
    httplib::Client client(address, port);
    client.set_connection_timeout(1);
    client.set_read_timeout(1);
    const auto page = client.Get("/");
    return page && page->status == 200 && page->body == indexHtml();
}

std::optional<int> WebServer::bind(int port) {
    if (port == 0) {
        impl_->port = impl_->server.bind_to_any_port(address);
        if (impl_->port <= 0) {
            return std::nullopt;
        }
    } else {
        if (!impl_->server.bind_to_port(address, port)) {
            impl_->server.stop();  // otherwise the library refuses to try another port
            return std::nullopt;
        }
        impl_->port = port;
    }
    return impl_->port;
}

void WebServer::run() { impl_->server.listen_after_bind(); }

void WebServer::stop() { impl_->server.stop(); }

}  // namespace florin
