#include "web_server.h"

#include <httplib.h>

#include <charconv>
#include <functional>
#include <mutex>
#include <random>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "json.h"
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

// Numbers separated by commas. No text means an empty list.
std::vector<int> parseSquares(const std::string& text) {
    std::vector<int> result;
    std::istringstream stream(text);
    for (std::string part; std::getline(stream, part, ',');) {
        const auto square = parseNumber<int>(part);
        if (!square) {
            throw std::invalid_argument("Choose properties to trade.");
        }
        result.push_back(*square);
    }
    return result;
}

void sendJson(httplib::Response& response, int status, const std::string& body) {
    response.status = status;
    response.set_content(body, "application/json");
}

void sendError(httplib::Response& response, int status, const std::string& message) {
    sendJson(response, status, "{\"error\":" + jsonString(message) + "}");
}

}  // namespace

struct WebServer::Impl {
    using Move = std::function<void(const httplib::Request&, Game&)>;

    Impl(Logger logger, std::optional<std::uint32_t> fixedSeed) : session(std::move(logger)), seed(fixedSeed) {}

    void addRoutes();
    void addMove(const std::string& path, const Move& action);
    void play(const httplib::Request& request, httplib::Response& response, const Move& action);
    void startGame(const httplib::Request& request, httplib::Response& response);

    httplib::Server server;
    std::mutex mutex;
    Session session;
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
        response.set_header("Content-Security-Policy", "default-src 'self'; img-src 'self' data:; frame-ancestors 'none'");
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
    server.Post("/api/new", [this](const httplib::Request& request, httplib::Response& response) {
        startGame(request, response);
    });
    server.Post("/api/quit", [this](const httplib::Request&, httplib::Response& response) {
        sendJson(response, 200, "{\"phase\":\"closed\"}");
        server.stop();
    });

    const auto requireHuman = [](const Game& game) {
        if (!game.players()[static_cast<std::size_t>(game.actor())].human) {
            throw std::logic_error("It is not your turn.");
        }
    };
    addMove("/api/roll", [requireHuman](const httplib::Request&, Game& game) {
        requireHuman(game);
        game.roll();
    });
    const auto saidYes = [](const httplib::Request& request) {
        const std::string choice = request.get_param_value("choice");
        if (choice != "yes" && choice != "no") {
            throw std::invalid_argument("The choice must be yes or no.");
        }
        return choice == "yes";
    };
    addMove("/api/decide", [requireHuman, saidYes](const httplib::Request& request, Game& game) {
        requireHuman(game);
        game.decide(saidYes(request));
    });
    addMove("/api/bid", [requireHuman](const httplib::Request& request, Game& game) {
        requireHuman(game);
        const auto amount = parseNumber<int>(request.get_param_value("amount"));
        if (!amount) {
            throw std::invalid_argument("The bid must be a whole number.");
        }
        game.bid(*amount);
    });
    addMove("/api/pass", [requireHuman](const httplib::Request&, Game& game) {
        requireHuman(game);
        game.pass();
    });
    addMove("/api/trade", [requireHuman](const httplib::Request& request, Game& game) {
        requireHuman(game);
        const auto to = parseNumber<int>(request.get_param_value("to"));
        const auto cash = parseNumber<int>(request.get_param_value("cash"));
        if (!to || !cash) {
            throw std::invalid_argument("Choose a player and whole numbers of florins.");
        }
        game.propose({game.currentPlayer(), *to, parseSquares(request.get_param_value("give")),
                      parseSquares(request.get_param_value("take")), *cash});
    });
    addMove("/api/answer", [requireHuman, saidYes](const httplib::Request& request, Game& game) {
        requireHuman(game);
        game.answer(saidYes(request));
    });
    addMove("/api/prison", [requireHuman](const httplib::Request& request, Game& game) {
        requireHuman(game);
        const std::string how = request.get_param_value("how");
        if (how != "card" && how != "fine") {
            throw std::invalid_argument("Use a card or pay the fine.");
        }
        game.leavePrison(how == "card");
    });
    addMove("/api/build", [requireHuman](const httplib::Request& request, Game& game) {
        requireHuman(game);
        const auto square = parseNumber<int>(request.get_param_value("square"));
        if (!square) {
            throw std::invalid_argument("Choose a square to build on.");
        }
        game.build(*square);
    });
    addMove("/api/cpu", [](const httplib::Request&, Game& game) { game.playCpuTurn(); });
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
        session.apply([&request, &action](Game& game) { action(request, game); });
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
    if ((board != "quick" && board != "standard") || (level != "easy" && level != "normal" && level != "hard")) {
        sendError(response, 400, "Choose a board and a computer level.");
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
        settings.mode = board == "standard" ? Mode::Standard : Mode::Quick;
        settings.withHuman = mode == "play";
        settings.name = request.get_param_value("name");
        settings.players = *players;
        settings.rounds = *rounds;
        settings.level = level == "easy" ? Level::Easy : level == "hard" ? Level::Hard : Level::Normal;
        session.start(settings, *code);
        sendJson(response, 200, session.json());
    } catch (const std::invalid_argument& error) {
        sendError(response, 400, error.what());
    }
}

WebServer::WebServer(Logger logger, std::optional<std::uint32_t> seed)
    : impl_(std::make_unique<Impl>(std::move(logger), seed)) {
    impl_->addRoutes();
}

WebServer::~WebServer() = default;

std::optional<int> WebServer::bind(int port) {
    if (port == 0) {
        impl_->port = impl_->server.bind_to_any_port(address);
        if (impl_->port <= 0) {
            return std::nullopt;
        }
    } else {
        if (!impl_->server.bind_to_port(address, port)) {
            return std::nullopt;
        }
        impl_->port = port;
    }
    return impl_->port;
}

void WebServer::run() { impl_->server.listen_after_bind(); }

void WebServer::stop() { impl_->server.stop(); }

}  // namespace florin
