#pragma once

#include <optional>
#include <string>
#include <vector>

#include "random.h"

namespace florin {

enum class SquareType {
    Start,
    Rest,  // nothing happens here
    // Quick board
    Economy,
    Standard,
    Luxury,
    // Standard board
    Street,
    Gate,
    Utility,
    Tax,
    Fortune,  // draw a card
    Council,  // draw a card
    Prison,
    Arrest
};

struct Square {
    std::string name;
    SquareType type = SquareType::Rest;
    int group = -1;      // streets, gates and utilities belong to a group
    int price = 0;       // for a tax square, the amount to pay
    int buildPrice = 0;  // one building; 0 if nothing can be built
    // Rent by building level. For gates and utilities, by number owned;
    // the utility values are multiplied by the dice.
    std::vector<int> rents;
    std::optional<int> owner;  // player id
    int level = 0;             // buildings; the highest level is a hotel
    bool mortgaged = false;    // charges no rent until it is paid off

    bool isProperty() const { return !rents.empty(); }
    int maxLevel() const { return buildPrice > 0 ? static_cast<int>(rents.size()) - 1 : 0; }
    bool hasHotel() const { return level > 0 && level == maxLevel(); }
    int mortgage() const { return price / 2; }
    // Paying off a mortgage costs 10% interest, rounded up.
    int redemption() const { return mortgage() + (mortgage() + 9) / 10; }
    // The price of the property and its buildings, less the mortgage.
    int value() const { return price + level * buildPrice - (mortgaged ? mortgage() : 0); }
    void release();
};

using Board = std::vector<Square>;

Square makeSquare(SquareType type, std::string name);

// 28 squares in playing order. Index 0 is the start; the 24 properties are shuffled.
Board makeQuickBoard(Random& random);
// 40 squares in a fixed order.
Board makeStandardBoard();

}  // namespace florin
