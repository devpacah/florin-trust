#include "event_text.h"

#include <cstddef>
#include <string>
#include <vector>

namespace florin {

std::string describe(const Game& game, const Event& event) {
    const auto name = [&game](int id) { return game.players().at(static_cast<std::size_t>(id)).name; };
    // "You" is only written with a capital at the start of a sentence.
    const auto receiver = [&name, &event] {
        if (event.other < 0) {
            return std::string("the bank");
        }
        return name(event.other) == "You" ? std::string("you") : name(event.other);
    };
    const auto square = [&game, &event] { return game.board().at(static_cast<std::size_t>(event.square)).name; };
    const auto money = [](int amount) { return std::to_string(amount) + (amount == 1 ? " florin" : " florins"); };
    const auto dice = [&event] { return std::to_string(event.dice.first) + " + " + std::to_string(event.dice.second); };

    // The properties and money that one side of a trade gives.
    const auto goods = [&game, &money](const std::vector<int>& squares, int prisonCards, int cash) {
        std::string text;
        for (int index : squares) {
            text += (text.empty() ? "" : ", ") + game.board().at(static_cast<std::size_t>(index)).name;
        }
        if (prisonCards > 0) {
            text += (text.empty() ? "" : ", ") +
                    (prisonCards == 1 ? "a prison card" : std::to_string(prisonCards) + " prison cards");
        }
        if (cash > 0) {
            text += (text.empty() ? "" : " and ") + money(cash);
        }
        return text.empty() ? std::string("nothing") : text;
    };

    switch (event.type) {
        case EventType::OrderRoll: return name(event.player) + " rolled " + dice() + " for the turn order.";
        case EventType::OrderTie: return "Tie: " + std::to_string(event.amount) + " players rolled again.";
        case EventType::SeatBonus:
            return name(event.player) + " received " + money(event.amount) + " extra for starting later.";
        case EventType::RoundStarted: return "Round " + std::to_string(event.amount);
        case EventType::Moved: return name(event.player) + " rolled " + dice() + " and moved to " + square() + ".";
        case EventType::StartBonus: return name(event.player) + " collected " + money(event.amount) + " at the start.";
        case EventType::PotCollected:
            return name(event.player) + " took " + money(event.amount) + " from the pot on " + square() + ".";
        case EventType::RentPaid:
            return name(event.player) + " paid " + money(event.amount) + " rent to " + receiver() + ".";
        case EventType::TaxPaid: return name(event.player) + " paid " + money(event.amount) + " tax.";
        case EventType::Bought: return name(event.player) + " bought " + square() + " for " + money(event.amount) + ".";
        case EventType::Built:
            return name(event.player) + (event.hotel ? " built a hotel on " : " built a house on ") + square() +
                   " for " + money(event.amount) + ".";
        case EventType::Declined:
            return name(event.player) + " chose not to spend " + money(event.amount) + " on " + square() + ".";
        case EventType::CannotAfford:
            return name(event.player) + " could not afford " + money(event.amount) + " for " + square() + ".";
        case EventType::AuctionStarted: return square() + " is up for auction.";
        case EventType::Bid: return name(event.player) + " bid " + money(event.amount) + ".";
        case EventType::AuctionWon:
            return name(event.player) + " won the auction for " + square() + " with " + money(event.amount) + ".";
        case EventType::AuctionUnsold: return "Nobody bid for " + square() + ".";
        case EventType::TradeOffered:
            return name(event.player) + " offered " + receiver() + " " +
                   goods(event.trade.give, event.trade.giveCards, event.trade.cash) + " for " +
                   goods(event.trade.take, event.trade.takeCards, -event.trade.cash) + ".";
        case EventType::TradeAccepted: return name(event.player) + " accepted the trade.";
        case EventType::TradeRefused: return name(event.player) + " refused the trade.";
        case EventType::ExtraRoll: return name(event.player) + " rolled a double and played again.";
        case EventType::ThirdDouble: return name(event.player) + " rolled " + dice() + ", the third double in a row.";
        case EventType::Arrested: return name(event.player) + " went to prison.";
        case EventType::StayedInPrison: return name(event.player) + " rolled " + dice() + " in prison, not a double.";
        case EventType::LeftByDouble: return name(event.player) + " rolled " + dice() + " and left the prison.";
        case EventType::LeftByCard: return name(event.player) + " used a card to leave the prison.";
        case EventType::CardDrawn:
            return name(event.player) +
                   " drew a card: " + cards(event.other).at(static_cast<std::size_t>(event.amount)).text;
        case EventType::CardMoved: return name(event.player) + " moved to " + square() + ".";
        case EventType::Received:
            return name(event.player) + " received " + money(event.amount) + " from " + receiver() + ".";
        case EventType::Paid:
            return name(event.player) + " paid " + money(event.amount) + " to " +
                   (event.other < 0 && game.config().pot ? "the pot" : receiver()) + ".";
        case EventType::NothingToDo:
            if (game.board().at(static_cast<std::size_t>(event.square)).type == SquareType::Prison) {
                return name(event.player) + " only visited the prison.";
            }
            return name(event.player) + " had nothing to do on " + square() + ".";
        case EventType::Bankrupt:
            return name(event.player) + " owed " + money(event.due) + " to " + receiver() + " on " + square() +
                   ", had only " + std::to_string(event.amount) + " and went bankrupt.";
        case EventType::MustRaise:
            return name(event.player) + " owed " + money(event.amount) + " to " + receiver() +
                   " and had to raise money.";
        case EventType::Mortgaged:
            return name(event.player) + " mortgaged " + square() + " for " + money(event.amount) + ".";
        case EventType::Redeemed:
            return name(event.player) + " paid off the mortgage on " + square() + " for " + money(event.amount) + ".";
        case EventType::SoldBuilding:
            return name(event.player) + (event.hotel ? " sold the hotel on " : " sold a house on ") + square() +
                   " for " + money(event.amount) + ".";
        case EventType::SoldEverything:
            return name(event.player) + " sold all buildings" + (event.square < 0 ? "" : " around " + square()) +
                   " for " + money(event.amount) + ".";
        case EventType::TookOver:
            return name(event.player) + " took over " + std::to_string(event.amount) +
                   (event.amount == 1 ? " property" : " properties") + " from " + receiver() + ".";
        case EventType::NoRent: return name(event.player) + " paid no rent: " + square() + " is mortgaged.";
        case EventType::LastStanding: return "Only one player is left.";
        case EventType::RoundLimit: return "The last round is over.";
        case EventType::Winner: return name(event.player) + " won with a total of " + money(event.amount) + ".";
    }
    return {};
}

}  // namespace florin
