#include "moves.h"

#include <charconv>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace florin {
namespace {

int toNumber(const std::string& text) {
    int value = 0;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc() || result.ptr != end) {
        throw std::invalid_argument("Use whole numbers.");
    }
    return value;
}

bool toAnswer(const std::string& text) {
    if (text != "yes" && text != "no") {
        throw std::invalid_argument("The choice must be yes or no.");
    }
    return text == "yes";
}

// "1,3", or "-" for none.
std::vector<int> toSquares(const std::string& text) {
    std::vector<int> result;
    if (text != "-") {
        std::istringstream stream(text);
        for (std::string part; std::getline(stream, part, ',');) {
            result.push_back(toNumber(part));
        }
    }
    return result;
}

}  // namespace

void applyMove(Game& game, const std::string& move) {
    std::vector<std::string> words;
    std::istringstream stream(move);
    for (std::string word; std::getline(stream, word, ' ');) {
        words.push_back(word);
    }
    if (move.empty() || move.back() == ' ') {
        throw std::invalid_argument("This move does not exist.");
    }
    const auto is = [&words](const char* name, std::size_t arguments) {
        return words.size() == arguments + 1 && words[0] == name;
    };
    if (is("cpu", 0)) {
        game.playCpuTurn();
        return;
    }
    if (!game.players()[static_cast<std::size_t>(game.actor())].human) {
        throw std::logic_error("It is not your turn.");
    }
    if (is("roll", 0)) {
        game.roll();
    } else if (is("decide", 1)) {
        game.decide(toAnswer(words[1]));
    } else if (is("build", 1)) {
        game.build(toNumber(words[1]));
    } else if (is("sell", 1)) {
        game.sellBuilding(toNumber(words[1]));
    } else if (is("mortgage", 1)) {
        game.mortgage(toNumber(words[1]));
    } else if (is("redeem", 1)) {
        game.redeem(toNumber(words[1]));
    } else if (is("raise", 0)) {
        game.raiseMoney();
    } else if (is("bid", 1)) {
        game.bid(toNumber(words[1]));
    } else if (is("pass", 0)) {
        game.pass();
    } else if (is("trade", 6)) {
        game.propose({game.currentPlayer(), toNumber(words[1]), toSquares(words[2]), toSquares(words[3]),
                      toNumber(words[4]), toNumber(words[5]), toNumber(words[6])});
    } else if (is("answer", 1)) {
        game.answer(toAnswer(words[1]));
    } else if (is("prison", 1) && (words[1] == "card" || words[1] == "fine")) {
        game.leavePrison(words[1] == "card");
    } else {
        throw std::invalid_argument("This move does not exist.");
    }
}

}  // namespace florin
