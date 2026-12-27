#include "json.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numeric>
#include <string>
#include <vector>

#include "event_text.h"
#include "statistics.h"

namespace florin {
namespace {

const char* text(bool value) { return value ? "true" : "false"; }

const char* text(SquareType type) {
    switch (type) {
        case SquareType::Start: return "start";
        case SquareType::Rest: return "rest";
        case SquareType::Economy: return "economy";
        case SquareType::Standard: return "standard";
        case SquareType::Luxury: return "luxury";
        case SquareType::Street: return "street";
        case SquareType::Gate: return "gate";
        case SquareType::Utility: return "utility";
        case SquareType::Tax: return "tax";
        case SquareType::Fortune: return "fortune";
        case SquareType::Council: return "council";
        case SquareType::Prison: return "prison";
        case SquareType::Arrest: return "arrest";
    }
    return "";
}

const char* text(Phase phase) {
    switch (phase) {
        case Phase::AwaitRoll: return "roll";
        case Phase::AwaitBuy: return "buy";
        case Phase::AwaitBuild: return "build";
        case Phase::AwaitBid: return "bid";
        case Phase::AwaitTrade: return "trade";
        case Phase::AwaitPayment: return "pay";
        case Phase::Over: return "over";
    }
    return "";
}

// The page only needs to tell a few kinds of event apart.
const char* category(EventType type) {
    switch (type) {
        case EventType::RoundStarted: return "round";
        case EventType::CardDrawn: return "card";
        case EventType::TradeAccepted:
        case EventType::TradeRefused: return "trade";
        case EventType::RentPaid:
        case EventType::TaxPaid:
        case EventType::Mortgaged:
        case EventType::Redeemed:
        case EventType::SoldBuilding:
        case EventType::SoldEverything:
        case EventType::Received:
        case EventType::Paid:
        case EventType::PotCollected:
        case EventType::StartBonus: return "money";
        case EventType::Bought:
        case EventType::AuctionWon:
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
           ",\"cash\":" + number(player.cash) + ",\"score\":" + number(game.score(id)) +
           ",\"prisonTurn\":" + number(player.prisonTurn) +
           ",\"prisonCards\":" + number(static_cast<int>(player.prisonCards.size())) +
           ",\"position\":" + number(player.position) + ",\"bankrupt\":" + text(player.bankrupt) + "}";
}

std::string squareJson(const Game& game, int index) {
    const Square& square = game.board()[static_cast<std::size_t>(index)];
    return "{\"name\":" + jsonString(square.name) + ",\"type\":\"" + text(square.type) +
           "\",\"group\":" + number(square.group) + ",\"property\":" + text(square.isProperty()) +
           ",\"price\":" + number(square.price) + ",\"buildPrice\":" + number(square.buildPrice) +
           ",\"rents\":" + array(square.rents, number) + ",\"rent\":" + number(game.rent(index)) +
           ",\"owner\":" + (square.owner ? number(*square.owner) : std::string("null")) +
           ",\"level\":" + number(square.level) + ",\"hotel\":" + text(square.hasHotel()) +
           ",\"tradable\":" + text(game.tradable(index)) + ",\"mortgaged\":" + text(square.mortgaged) +
           ",\"mortgage\":" + number(square.mortgage()) + ",\"redemption\":" + number(square.redemption()) +
           ",\"sale\":" + number(game.salePrice(index)) + "}";
}

std::string auctionJson(const Game& game) {
    if (game.phase() != Phase::AwaitBid) {
        return "null";
    }
    const Auction& auction = game.auction();
    return "{\"square\":" + number(auction.square) + ",\"bid\":" + number(auction.bid) +
           ",\"leader\":" + number(auction.leader) + ",\"minimum\":" + number(game.minimumBid()) + "}";
}

std::string tradeJson(const Game& game) {
    if (game.phase() != Phase::AwaitTrade) {
        return "null";
    }
    const Trade& trade = game.trade();
    return "{\"from\":" + number(trade.from) + ",\"to\":" + number(trade.to) +
           ",\"give\":" + array(trade.give, number) + ",\"take\":" + array(trade.take, number) +
           ",\"cash\":" + number(trade.cash) + ",\"giveCards\":" + number(trade.giveCards) +
           ",\"takeCards\":" + number(trade.takeCards) + "}";
}

std::string debtJson(const Game& game) {
    if (game.phase() != Phase::AwaitPayment) {
        return "null";
    }
    return "{\"amount\":" + number(game.debt().amount) + ",\"creditor\":" + number(game.debt().creditor) + "}";
}

// The squares an event is about, so that the page can point at them.
std::string eventSquares(const Event& event) {
    std::vector<int> squares = event.trade.give;
    squares.insert(squares.end(), event.trade.take.begin(), event.trade.take.end());
    if (event.square >= 0) {
        squares.push_back(event.square);
    }
    return array(squares, number);
}

std::string statisticsJson(const Game& game) {
    const Statistics all = statistics(game);
    const auto player = [](const PlayerStatistics& p) {
        return "{\"rentReceived\":" + number(p.rentReceived) + ",\"rentPaid\":" + number(p.rentPaid) +
               ",\"properties\":" + number(p.properties) + ",\"buildings\":" + number(p.buildings) +
               ",\"trades\":" + number(p.trades) + ",\"arrests\":" + number(p.arrests) +
               ",\"bankruptIn\":" + number(p.bankruptIn) + "}";
    };
    const auto row = [](const std::vector<int>& totals) { return array(totals, number); };
    const Event& rent = all.highestRent;
    return "{\"players\":" + array(all.players, player) + ",\"totals\":" + array(game.totals(), row) +
           ",\"mostVisited\":" + number(all.mostVisited) + ",\"visits\":" + number(all.visits) +
           ",\"bestEarner\":" + number(all.bestEarner) + ",\"earned\":" + number(all.earned) +
           ",\"highestRent\":{\"amount\":" + number(rent.amount) + ",\"square\":" + number(rent.square) +
           ",\"player\":" + number(rent.player) + ",\"other\":" + number(rent.other) + "}}";
}

// 0, 1, 2 ... one for each item.
std::vector<int> indexes(std::size_t count) {
    std::vector<int> result(count);
    std::iota(result.begin(), result.end(), 0);
    return result;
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

std::string gameToJson(const Game& game, long version, std::uint32_t seed, const std::string& mode,
                       std::size_t maxEvents) {
    const Dice dice = game.lastDice();
    const auto player = [&game](int id) { return playerJson(game, id); };
    const auto square = [&game](int index) { return squareJson(game, index); };
    std::string out =
        "{\"version\":" + std::to_string(version) + ",\"code\":" + std::to_string(seed) +
        ",\"mode\":" + jsonString(mode) + ",\"phase\":\"" + text(game.phase()) +
        "\",\"round\":" + number(game.round()) + ",\"maxRounds\":" + number(game.maxRounds()) +
        ",\"startingCash\":" + number(game.config().startingCash) + ",\"auctions\":" + text(game.config().auctions) +
        ",\"trading\":" + text(game.config().trading) + ",\"doubleStart\":" + text(game.config().doubleStart) +
        ",\"pot\":" + (game.config().pot ? number(game.pot()) : "null") +
        ",\"current\":" + number(game.currentPlayer()) + ",\"actor\":" + number(game.actor()) +
        ",\"canTrade\":" + text(game.canTrade()) + ",\"auction\":" + auctionJson(game) +
        ",\"trade\":" + tradeJson(game) + ",\"debt\":" + debtJson(game) +
        ",\"mortgageable\":" + array(game.mortgageable(), number) + ",\"sellable\":" + array(game.sellable(), number) +
        ",\"redeemable\":" + array(game.redeemable(), number) + ",\"dice\":[" + number(dice.first) + "," +
        number(dice.second) + "],\"decisionPrice\":" + number(game.decisionPrice()) +
        ",\"order\":" + array(game.turnOrder(), number) + ",\"winners\":" + array(game.winners(), number) +
        ",\"players\":" + array(indexes(game.players().size()), player) +
        ",\"squares\":" + array(indexes(game.board().size()), square) +
        ",\"buildable\":" + array(game.buildable(), number) + ",\"events\":[";

    const std::vector<Event>& events = game.events();
    const std::size_t first = events.size() > maxEvents ? events.size() - maxEvents : 0;
    for (std::size_t i = first; i < events.size(); ++i) {
        if (i > first) {
            out += ',';
        }
        out += "{\"id\":" + std::to_string(i) + ",\"player\":" + number(events[i].player) + ",\"kind\":\"" +
               category(events[i].type) + "\",\"squares\":" + eventSquares(events[i]) +
               ",\"text\":" + jsonString(describe(game, events[i])) + "}";
    }
    out += "]";
    if (game.phase() == Phase::Over) {
        out += ",\"statistics\":" + statisticsJson(game);
    }
    return out + "}";
}

}  // namespace florin
