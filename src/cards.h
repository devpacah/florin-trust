#pragma once

#include <string>
#include <vector>

namespace florin {

enum class CardAction {
    Receive,      // value from the bank
    Pay,          // value to the bank
    MoveTo,       // to square `value`, collecting at the start on the way
    MoveBack,     // value squares
    NextGate,     // pay double rent if it is owned
    NextUtility,  // pay ten times the dice if it is owned
    Arrest,
    PrisonCard,   // keep it to leave the prison
    PayEach,      // value to every other player
    CollectEach,  // value from every other player, or all they have
    Repairs       // value per house, hotelValue per hotel
};

struct Card {
    std::string text;
    CardAction action;
    int value = 0;
    int hotelValue = 0;
};

constexpr int fortuneDeck = 0;
constexpr int councilDeck = 1;

// 16 cards each. They belong to the Standard board.
const std::vector<Card>& cards(int deck);

}  // namespace florin
