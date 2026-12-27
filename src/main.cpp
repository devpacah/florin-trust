#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "logger.h"
#include "saves.h"
#include "session.h"
#include "web_server.h"

namespace {

struct Options {
    std::optional<int> port;
    bool openBrowser = true;
    bool help = false;
    std::filesystem::path savePath = florin::SaveFolder::defaultPath();
    // Beside the saved games, because a double click can start the program in any folder.
    std::string logPath = (savePath / "florin-trust.log").string();
    std::optional<std::uint32_t> seed;
    int simulate = 0;
    int rounds = 50;
    int players = 4;
    florin::Mode mode = florin::Mode::Quick;
    florin::Level level = florin::Level::Normal;
};

void printHelp() {
    std::cout << "Florin Trust\n\n"
                 "Starts the game and opens it in your browser.\n\n"
                 "  --port N        use another port (default: 18450, or a free one if it is taken)\n"
                 "  --no-browser    only print the address\n"
                 "  --log FILE      log file (default: florin-trust.log in your folder for program data)\n"
                 "  --saves FOLDER  where games are saved (default: your folder for program data)\n"
                 "  --seed N        game code used when none is chosen in the menu\n"
                 "  --simulate N    play N computer-only games without the page and print a summary\n"
                 "  --rounds N      rounds per simulated game, 2 to 1000 (default: 50)\n"
                 "  --players N     players per simulated game, 2 to 6 (default: 4)\n"
                 "  --standard      simulate the Standard board instead of the Quick one\n"
                 "  --level NAME    computer level when simulating: easy, normal or hard\n"
                 "  --help          show this text\n";
}

template <typename Number>
Number numberFor(const std::string& option, const std::string& text, Number low, Number high) {
    Number value{};
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc() || result.ptr != end || value < low || value > high) {
        throw std::invalid_argument("Invalid value for " + option + ": " + text);
    }
    return value;
}

Options parse(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                throw std::invalid_argument("Missing value for " + option);
            }
            return argv[++i];
        };
        if (option == "--help") {
            options.help = true;
        } else if (option == "--no-browser") {
            options.openBrowser = false;
        } else if (option == "--log") {
            options.logPath = value();
        } else if (option == "--saves") {
            options.savePath = value();
        } else if (option == "--port") {
            options.port = numberFor(option, value(), 1, 65535);
        } else if (option == "--seed") {
            options.seed = numberFor<std::uint32_t>(option, value(), 0, UINT32_MAX);
        } else if (option == "--simulate") {
            options.simulate = numberFor(option, value(), 1, 1000000);
        } else if (option == "--rounds") {
            options.rounds =
                numberFor(option, value(), florin::GameConfig::minRounds, florin::GameConfig::maxRoundsAllowed);
        } else if (option == "--players") {
            options.players =
                numberFor(option, value(), florin::GameSettings::minPlayers, florin::GameSettings::maxPlayers);
        } else if (option == "--standard") {
            options.mode = florin::Mode::Standard;
        } else if (option == "--level") {
            const std::string level = value();
            if (!florin::levelNamed(level)) {
                throw std::invalid_argument("The level must be easy, normal or hard.");
            }
            options.level = *florin::levelNamed(level);
        } else {
            throw std::invalid_argument("Unknown option: " + option);
        }
    }
    return options;
}

void simulate(const Options& options) {
    const std::uint32_t firstSeed = options.seed ? *options.seed : std::random_device{}();
    florin::GameSettings settings;
    settings.mode = options.mode;
    settings.people.clear();
    settings.players = options.players;
    settings.rounds = options.rounds;
    settings.level = options.level;
    int withBankruptcy = 0;
    int lastStanding = 0;
    double winningScore = 0;
    std::vector<double> winsBySeat(static_cast<std::size_t>(options.players));
    for (int i = 0; i < options.simulate; ++i) {
        florin::Session session{florin::Logger{}};
        session.start(settings, firstSeed + static_cast<std::uint32_t>(i));
        while (session.game().phase() != florin::Phase::Over) {
            session.play("cpu");
        }
        const florin::Game& game = session.game();
        const auto bankrupt = std::count_if(game.players().begin(), game.players().end(),
                                            [](const florin::Player& p) { return p.bankrupt; });
        withBankruptcy += bankrupt > 0 ? 1 : 0;
        lastStanding += bankrupt == options.players - 1 ? 1 : 0;
        winningScore += game.score(game.winners().front());
        for (std::size_t seat = 0; seat < winsBySeat.size(); ++seat) {
            if (std::count(game.winners().begin(), game.winners().end(), game.turnOrder()[seat]) > 0) {
                winsBySeat[seat] += 1.0 / static_cast<double>(game.winners().size());
            }
        }
    }
    const double games = options.simulate;
    std::cout << "Games: " << options.simulate << ", players: " << options.players << ", rounds: " << options.rounds
              << ", first seed: " << firstSeed << "\nGames with a bankruptcy: " << 100.0 * withBankruptcy / games
              << "%\nGames with one player left: " << 100.0 * lastStanding / games
              << "%\nAverage winning total: " << winningScore / games << "\nWins by turn order:";
    for (double wins : winsBySeat) {
        std::cout << ' ' << 100.0 * wins / games << '%';
    }
    std::cout << '\n';
}

void openBrowser(const std::string& url) {
#if defined(_WIN32)
    const std::string command = "start \"\" \"" + url + "\"";
#elif defined(__APPLE__)
    const std::string command = "open '" + url + "'";
#else
    const std::string command = "xdg-open '" + url + "' >/dev/null 2>&1 &";
#endif
    if (std::system(command.c_str()) != 0) {
        std::cout << "The browser could not be opened. Please open the address yourself.\n";
    }
}

int run(int argc, char* argv[]) {
    const Options options = parse(argc, argv);
    if (options.help) {
        printHelp();
        return 0;
    }
    if (options.simulate > 0) {
        simulate(options);
        return 0;
    }

    // Before the log is opened, because it belongs to the game that is running.
    if (!options.port && florin::WebServer::runningAt(florin::WebServer::usualPort)) {
        const std::string url = "http://127.0.0.1:" + std::to_string(florin::WebServer::usualPort) + "/";
        std::cout << "Florin Trust is already running at " << url << "\n" << std::flush;
        if (options.openBrowser) {
            openBrowser(url);
        }
        return 0;
    }

    std::error_code ignored;  // the logger reports a file it cannot write
    const std::filesystem::path logFolder = std::filesystem::path(options.logPath).parent_path();
    if (logFolder == florin::SaveFolder::defaultPath() && !logFolder.empty()) {
        std::filesystem::create_directories(logFolder, ignored);
    }
    florin::Logger logger(options.logPath);
    if (!logger.ready()) {
        std::cerr << "Warning: cannot write the log file " << options.logPath << ". The game will not be logged.\n";
    }
    florin::WebServer server(std::move(logger), options.seed, options.savePath);
    std::optional<int> port = server.bind(options.port.value_or(florin::WebServer::usualPort));
    if (!port && !options.port) {
        port = server.bind(0);
    }
    if (!port) {
        std::cerr << "The port is not available. Try another one with --port.\n";
        return 1;
    }
    const std::string url = "http://127.0.0.1:" + std::to_string(*port) + "/";
    std::cout << "Florin Trust is running at " << url << "\nUse Quit in the page, or Ctrl+C here, to stop.\n"
              << std::flush;
    if (options.openBrowser) {
        openBrowser(url);
    }
    server.run();
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        return run(argc, argv);
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << "\nUse --help to see the options.\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "Unexpected error: " << error.what() << '\n';
        return 1;
    }
}
