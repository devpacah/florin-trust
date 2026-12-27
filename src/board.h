#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "random.h"

namespace florin {

enum class SquareType { Start, Corner, Economy, Standard, Luxury };
enum class Building { None, House, Hotel };

struct Square {
    std::string name;
    SquareType type = SquareType::Corner;
    int price = 0;
    int housePrice = 0;
    int hotelPrice = 0;
    std::array<int, 3> rents{};  // empty, house, hotel
    std::optional<int> owner;    // player id
    Building building = Building::None;

    bool isProperty() const;
    int rent() const;
    // Price of the next building, or nothing once there is a hotel.
    std::optional<int> nextBuildingPrice() const;
    // What was paid for the property and its buildings.
    int value() const;
    void release();
};

using Board = std::vector<Square>;

Square makeSquare(SquareType type, std::string name);

// 28 squares in playing order. Index 0 is the start; the 24 properties are shuffled.
Board makeQuickBoard(Random& random);

}  // namespace florin
