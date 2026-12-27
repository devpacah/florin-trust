#include "json.h"

#include <cstdio>
#include <numeric>
#include <vector>

#include "event_text.h"

namespace florin {
namespace {

const char* text(bool value) { return value ? "true" : "false"; }

const char* text(SquareType type) {
    switch (type) {
        case SquareType::Start: return "start";
        case SquareType::Corner: return "corner";
        case SquareType::Economy: return "economy";
        case SquareType::Standard: return "standard";
        case SquareType::Luxury: return "luxury";
    }
    return "";
}

const char* text(Phase phase) {
    switch (phase) {
        case Phase::AwaitRoll: return "roll";
        case Phase::AwaitBuy: return "buy";
        case Phase::AwaitBuild: return "build";
        case Phase::Over: return "over";
    }
    return "";
}

// The page only needs to tell a few kinds of event apart.
const char* category(EventType type) {
    switch (type) {
        case EventType::RoundStarted: return "round";
        case EventType::RentPaid:
        case EventType::StartBonus: return "money";
        case EventType::Bought:
        case EventType::Built: return "property";
        case EventType::Bankrupt: return "bankrupt";
        case EventType::Winner: return "winner";
        default: return "info";
    }
}

template <typename Items, typename Write>
std::string array(const Items& items, Write write) {
    std::string out = "[";
    for (const auto& item : items) {
        if (out.size() > 1) {
            out += ',';
        }
        out += write(item);
    }
    return out + "]";
}

std::string number(int value) { return std::to_string(value); }

std::string playerJson(const Game& game, int id) {
    const Player& player = game.players()[static_cast<std::size_t>(id)];
    return "{\"name\":" + jsonString(player.name) + ",\"human\":" + text(player.human) +
           ",\"cash\":" + number(player.cash) + ",\"score\":" + number(game.score(id)) + ",\"position\":" + number(player.position) +
           ",\"bankrupt\":" + text(player.bankrupt) + "}";
}

std::string squareJson(const Square& square) {
    return "{\"name\":" + jsonString(square.name) + ",\"type\":\"" + text(square.type) +
           "\",\"price\":" + number(square.price) + ",\"housePrice\":" + number(square.housePrice) +
           ",\"hotelPrice\":" + number(square.hotelPrice) + ",\"rents\":" + array(square.rents, number) +
           ",\"rent\":" + number(square.rent()) +
           ",\"owner\":" + (square.owner ? number(*square.owner) : std::string("null")) +
           ",\"building\":" + number(static_cast<int>(square.building)) + "}";
}

}  // namespace

std::string jsonString(const std::string& value) {
    std::string out = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char buffer[7];
            std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
            out += buffer;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

std::string gameToJson(const Game& game, long version, std::uint32_t seed, std::size_t maxEvents) {
    const Dice dice = game.lastDice();
    std::vector<int> ids(game.players().size());
    std::iota(ids.begin(), ids.end(), 0);
    std::string out = "{\"version\":" + std::to_string(version) + ",\"code\":" + std::to_string(seed) + ",\"phase\":\"" + text(game.phase()) +
                      "\",\"round\":" + number(game.round()) + ",\"maxRounds\":" + number(game.maxRounds()) +
                      ",\"current\":" + number(game.currentPlayer()) + ",\"dice\":[" + number(dice.first) + "," +
                      number(dice.second) + "],\"decisionPrice\":" + number(game.decisionPrice()) +
                      ",\"order\":" + array(game.turnOrder(), number) +
                      ",\"winners\":" + array(game.winners(), number) +
                      ",\"players\":" + array(ids, [&game](int id) { return playerJson(game, id); }) +
                      ",\"squares\":" + array(game.board(), squareJson) + ",\"events\":[";

    const std::vector<Event>& events = game.events();
    const std::size_t first = events.size() > maxEvents ? events.size() - maxEvents : 0;
    for (std::size_t i = first; i < events.size(); ++i) {
        if (i > first) {
            out += ',';
        }
        out += "{\"id\":" + std::to_string(i) + ",\"player\":" + number(events[i].player) + ",\"kind\":\"" +
               category(events[i].type) + "\",\"text\":" + jsonString(describe(game, events[i])) + "}";
    }
    return out + "]}";
}

}  // namespace florin
