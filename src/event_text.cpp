#include "event_text.h"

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
    const auto money = [](int amount) {
        return std::to_string(amount) + (amount == 1 ? " florin" : " florins");
    };
    const auto dice = [&event] {
        return std::to_string(event.dice.first) + " + " + std::to_string(event.dice.second);
    };

    switch (event.type) {
        case EventType::OrderRoll:
            return name(event.player) + " rolled " + dice() + " for the turn order.";
        case EventType::OrderTie:
            return "Tie: " + std::to_string(event.amount) + " players rolled again.";
        case EventType::SeatBonus:
            return name(event.player) + " received " + money(event.amount) + " extra for starting later.";
        case EventType::RoundStarted:
            return "Round " + std::to_string(event.amount);
        case EventType::Moved:
            return name(event.player) + " rolled " + dice() + " and moved to " + square() + ".";
        case EventType::StartBonus:
            return name(event.player) + " collected " + money(event.amount) + " at the start.";
        case EventType::RentPaid:
            return name(event.player) + " paid " + money(event.amount) + " rent to " + receiver() + ".";
        case EventType::TaxPaid:
            return name(event.player) + " paid " + money(event.amount) + " tax.";
        case EventType::Bought:
            return name(event.player) + " bought " + square() + " for " + money(event.amount) + ".";
        case EventType::Built:
            return name(event.player) + (event.hotel ? " built a hotel on " : " built a house on ") + square() + " for " + money(event.amount) + ".";
        case EventType::Declined:
            return name(event.player) + " chose not to spend " + money(event.amount) + " on " + square() + ".";
        case EventType::CannotAfford:
            return name(event.player) + " could not afford " + money(event.amount) + " for " + square() + ".";
        case EventType::NothingToDo:
            return name(event.player) + " had nothing to do on " + square() + ".";
        case EventType::Bankrupt:
            return name(event.player) + " owed " + money(event.due) + " to " + receiver() + " on " +
                   square() + ", had only " + std::to_string(event.amount) + " and went bankrupt.";
        case EventType::LastStanding:
            return "Only one player is left.";
        case EventType::RoundLimit:
            return "The last round is over.";
        case EventType::Winner:
            return name(event.player) + " won with a total of " + money(event.amount) + ".";
    }
    return {};
}

}  // namespace florin
