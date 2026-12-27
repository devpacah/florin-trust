#include "cards.h"

#include <vector>

namespace florin {

const std::vector<Card>& cards(int deck) {
    static const std::vector<Card> fortune{
        {"A fair wind carries you to the start.", CardAction::MoveTo, 0},
        {"The silk merchants invite you to Silk Hill.", CardAction::MoveTo, 24},
        {"It is harvest time at Olive Court. Go there.", CardAction::MoveTo, 11},
        {"The Regent asks to see you at Regent Hall.", CardAction::MoveTo, 39},
        {"Meet a trader at River Gate.", CardAction::MoveTo, 5},
        {"Ride to the next gate. If it is owned, pay double rent.", CardAction::NextGate},
        {"Escort a caravan to the next gate. If it is owned, pay double rent.", CardAction::NextGate},
        {"Inspect the next utility. If it is owned, pay ten times your dice.", CardAction::NextUtility},
        {"Your ship returns with spices. Receive 150 florins.", CardAction::Receive, 150},
        {"A loan is repaid with interest. Receive 50 florins.", CardAction::Receive, 50},
        {"The captain of the guard owes you a favour. Keep this card to leave the prison.", CardAction::PrisonCard},
        {"You took a wrong turn. Go back three squares.", CardAction::MoveBack, 3},
        {"Your account books do not add up. Go to prison.", CardAction::Arrest},
        {"A storm damages your roofs. Pay 25 florins for each house and 100 for each hotel.", CardAction::Repairs, 25,
         100},
        {"Your cart blocked the bridge. Pay 15 florins.", CardAction::Pay, 15},
        {"You host a banquet. Pay every other player 50 florins.", CardAction::PayEach, 50}};
    static const std::vector<Card> council{
        {"The council opens the festival. Go to the start.", CardAction::MoveTo, 0},
        {"A counting error in your favour. Receive 200 florins.", CardAction::Receive, 200},
        {"Your wool sells well. Receive 100 florins.", CardAction::Receive, 100},
        {"An aunt remembers you in her will. Receive 100 florins.", CardAction::Receive, 100},
        {"The guild returns your deposit. Receive 100 florins.", CardAction::Receive, 100},
        {"You sell a painting. Receive 50 florins.", CardAction::Receive, 50},
        {"You give the council good advice. Receive 25 florins.", CardAction::Receive, 25},
        {"The council returns some of your tax. Receive 20 florins.", CardAction::Receive, 20},
        {"Second prize in the archery contest. Receive 10 florins.", CardAction::Receive, 10},
        {"It is your name day. Every other player gives you 10 florins.", CardAction::CollectEach, 10},
        {"The council signs your pardon. Keep this card to leave the prison.", CardAction::PrisonCard},
        {"You insulted a councillor. Go to prison.", CardAction::Arrest},
        {"The hospital needs money. Pay 100 florins.", CardAction::Pay, 100},
        {"The physician sends a bill. Pay 50 florins.", CardAction::Pay, 50},
        {"Your apprentice needs new tools. Pay 50 florins.", CardAction::Pay, 50},
        {"The streets are repaved. Pay 40 florins for each house and 115 for each hotel.", CardAction::Repairs, 40,
         115}};
    return deck == fortuneDeck ? fortune : council;
}

}  // namespace florin
