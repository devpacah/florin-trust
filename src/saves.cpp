#include "saves.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace florin {
namespace {

namespace fs = std::filesystem;

// The number at the end is the version of the format. Older ones can still be read:
// 1 (Florin Trust 0.5) knows at most one person, 2 (1.0) no house rules, and 3 (1.1)
// only the starting money and auctions.
constexpr const char* header = "florin-trust-save ";
constexpr int currentFormat = 4;
constexpr std::uintmax_t largestFile = 8'000'000;

template <typename Number>
std::optional<Number> number(const std::string& text) {
    Number value{};
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc() && result.ptr == end ? std::optional<Number>(value) : std::nullopt;
}

std::optional<std::string> readFile(const fs::path& path) {
    std::error_code error;
    if (!fs::is_regular_file(path, error) || fs::file_size(path, error) > largestFile || error) {
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return file ? std::optional<std::string>(text.str()) : std::nullopt;
}

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

}  // namespace

std::string toText(const SavedGame& game) {
    const GameConfig config = makeConfig(game.settings);
    std::ostringstream out;
    out << header << currentFormat << "\nsaved " << game.savedAt << "\nround " << game.round << "\nboard "
        << name(game.settings.mode) << "\npeople " << game.settings.people.size();
    for (const std::string& person : game.settings.people) {
        out << "\nname " << person;
    }
    out << "\nplayers " << game.settings.players << "\nrounds " << game.settings.rounds << "\nlevel "
        << name(game.settings.level) << "\ncash " << config.startingCash << "\nauctions " << onOff(config.auctions)
        << "\ndouble-start " << onOff(config.doubleStart) << "\ntrading " << onOff(config.trading) << "\npot "
        << onOff(config.pot) << "\ncode " << game.seed << "\nfingerprint " << game.fingerprint << "\nmoves "
        << game.moves.size() << '\n';
    for (const std::string& move : game.moves) {
        out << move << '\n';
    }
    out << "end\n";
    return out.str();
}

std::optional<SavedGame> fromText(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    const std::string start = header;
    if (!std::getline(in, line) || line.compare(0, start.size(), start) != 0) {
        return std::nullopt;
    }
    const int format = number<int>(line.substr(start.size())).value_or(0);
    if (format < 1 || format > currentFormat) {
        return std::nullopt;
    }
    const bool first = format == 1;
    // Every line is "key value", always in the same order.
    bool complete = true;
    const auto value = [&](const std::string& key) {
        if (!std::getline(in, line) || line.compare(0, key.size() + 1, key + " ") != 0) {
            complete = false;
            return std::string();
        }
        return line.substr(key.size() + 1);
    };
    const auto savedAt = number<long long>(value("saved"));
    const auto round = number<int>(value("round"));
    const auto mode = modeNamed(value("board"));
    const auto peopleCount = number<int>(value(first ? "human" : "people"));
    if (!peopleCount || *peopleCount < 0 || *peopleCount > GameSettings::maxPlayers) {
        return std::nullopt;
    }
    std::vector<std::string> people;
    for (int i = 0; i < *peopleCount; ++i) {
        people.push_back(value("name"));
    }
    if (first && *peopleCount == 0) {
        value("name");  // was always written
    }
    const auto players = number<int>(value("players"));
    const auto rounds = number<int>(value("rounds"));
    const auto level = levelNamed(value("level"));
    std::optional<int> cash;
    std::optional<bool> auctions;
    std::optional<bool> doubleStart = false;
    std::optional<bool> trading;
    std::optional<bool> pot = false;
    if (format >= 3) {
        cash = number<int>(value("cash"));
        auctions = isOn(value("auctions"));
        complete = complete && cash && auctions;
    }
    if (format >= 4) {
        doubleStart = isOn(value("double-start"));
        trading = isOn(value("trading"));
        pot = isOn(value("pot"));
        complete = complete && doubleStart && trading && pot;
    }
    const auto seed = number<std::uint32_t>(value("code"));
    const auto fingerprint = number<std::uint64_t>(value("fingerprint"));
    const auto count = number<std::size_t>(value("moves"));
    if (!complete || !savedAt || !round || !mode || !players || !rounds || !level || !seed || !fingerprint || !count) {
        return std::nullopt;
    }
    SavedGame game;
    game.settings = {*mode, people, *players, *rounds, *level, cash, auctions, *doubleStart, trading, *pot};
    game.seed = *seed;
    game.fingerprint = *fingerprint;
    game.savedAt = *savedAt;
    game.round = *round;
    while (std::getline(in, line) && line != "end") {
        game.moves.push_back(line);
    }
    if (line != "end" || game.moves.size() != *count) {
        return std::nullopt;
    }
    try {
        makeConfig(game.settings);
    } catch (const std::invalid_argument&) {
        return std::nullopt;  // for example 99 players
    }
    return game;
}

fs::path SaveFolder::defaultPath() {
#if defined(_WIN32)
    const std::string base = environment("APPDATA");
    return base.empty() ? fs::path() : fs::path(base) / "Florin Trust";
#elif defined(__APPLE__)
    const std::string home = environment("HOME");
    return home.empty() ? fs::path() : fs::path(home) / "Library" / "Application Support" / "Florin Trust";
#else
    const std::string data = environment("XDG_DATA_HOME");
    const std::string home = environment("HOME");
    if (!data.empty()) {
        return fs::path(data) / "florin-trust";
    }
    return home.empty() ? fs::path() : fs::path(home) / ".local" / "share" / "florin-trust";
#endif
}

// Only "auto" and numbers are names, so a request can never reach another file.
fs::path SaveFolder::file(const std::string& id) const {
    const auto numbered = number<int>(id);
    if (path_.empty() || (id != "auto" && (!numbered || *numbered < 1 || std::to_string(*numbered) != id))) {
        throw std::runtime_error("There is no such saved game.");
    }
    return path_ / (id + ".save");
}

std::vector<SaveFolder::Entry> SaveFolder::list() const {
    std::vector<Entry> entries;
    std::error_code error;
    if (path_.empty()) {
        return entries;
    }
    for (fs::directory_iterator it(path_, error), end; !error && it != end; it.increment(error)) {
        const std::string id = it->path().stem().string();
        const bool named = id == "auto" || number<int>(id).value_or(0) > 0;
        if (!named || it->path().extension() != ".save") {
            continue;
        }
        const auto text = readFile(it->path());
        auto game = text ? fromText(*text) : std::nullopt;
        if (game) {
            entries.push_back({id, std::move(*game)});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if ((a.id == "auto") != (b.id == "auto")) {
            return a.id == "auto";
        }
        return a.game.savedAt != b.game.savedAt ? a.game.savedAt > b.game.savedAt : a.id > b.id;
    });
    return entries;
}

SavedGame SaveFolder::read(const std::string& id) const {
    const auto text = readFile(file(id));
    auto game = text ? fromText(*text) : std::nullopt;
    if (!game) {
        throw std::runtime_error("This saved game is missing or damaged.");
    }
    return std::move(*game);
}

// Writes a second file first, so that a full disk cannot destroy an older save.
void SaveFolder::write(const std::string& id, const SavedGame& game) const {
    const fs::path target = file(id);
    fs::path temporary = target;
    temporary += ".new";
    std::error_code error;
    fs::create_directories(path_, error);
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << toText(game);
        out.close();
        if (!out) {
            fs::remove(temporary, error);
            throw std::runtime_error("The game could not be saved in " + path_.string() + ".");
        }
    }
    fs::rename(temporary, target, error);
    if (error) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw std::runtime_error("The game could not be saved in " + path_.string() + ".");
    }
}

std::string SaveFolder::writeNew(const SavedGame& game) const {
    int next = 1;
    std::error_code error;
    // Counts damaged files too, so that none is overwritten.
    while (!path_.empty() && fs::exists(path_ / (std::to_string(next) + ".save"), error)) {
        ++next;
    }
    if (path_.empty()) {
        throw std::runtime_error("There is no folder for saved games. Use --saves to choose one.");
    }
    write(std::to_string(next), game);
    return std::to_string(next);
}

void SaveFolder::remove(const std::string& id) const {
    std::error_code error;
    fs::remove(file(id), error);
    if (error) {
        throw std::runtime_error("The saved game could not be deleted.");
    }
}

}  // namespace florin
