#include "board.h"

#include <cstddef>
#include <utility>

namespace florin {

bool Square::isProperty() const {
    return type != SquareType::Start && type != SquareType::Corner;
}

int Square::rent() const {
    return rents[static_cast<std::size_t>(building)];
}

std::optional<int> Square::nextBuildingPrice() const {
    if (!isProperty() || building == Building::Hotel) {
        return std::nullopt;
    }
    return building == Building::None ? housePrice : hotelPrice;
}

int Square::value() const {
    int total = price;
    if (building != Building::None) {
        total += housePrice;
    }
    if (building == Building::Hotel) {
        total += hotelPrice;
    }
    return total;
}

void Square::release() {
    owner.reset();
    building = Building::None;
}

Square makeSquare(SquareType type, std::string name) {
    Square square;
    square.name = std::move(name);
    square.type = type;
    const auto setPrices = [&square](int price, int building, std::array<int, 3> rents) {
        square.price = price;
        square.housePrice = building;
        square.hotelPrice = building;
        square.rents = rents;
    };
    switch (type) {
        case SquareType::Economy: setPrices(6, 3, {3, 9, 18}); break;
        case SquareType::Standard: setPrices(10, 5, {5, 15, 30}); break;
        case SquareType::Luxury: setPrices(20, 10, {10, 30, 60}); break;
        case SquareType::Start:
        case SquareType::Corner: break;
    }
    return square;
}

Board makeQuickBoard(Random& random) {
    static const std::array<const char*, 28> names{
        "H8", "H7", "H6", "H5", "H4", "H3", "H2", "H1", "G1", "F1", "E1", "D1", "C1", "B1",
        "A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8", "B8", "C8", "D8", "E8", "F8", "G8"};

    std::vector<SquareType> types;
    types.insert(types.end(), 8, SquareType::Economy);
    types.insert(types.end(), 10, SquareType::Standard);
    types.insert(types.end(), 6, SquareType::Luxury);
    for (std::size_t i = types.size() - 1; i > 0; --i) {
        std::swap(types[i], types[static_cast<std::size_t>(random.between(0, static_cast<int>(i)))]);
    }

    Board board;
    std::size_t nextType = 0;
    for (std::size_t i = 0; i < names.size(); ++i) {
        SquareType type = SquareType::Corner;
        if (i == 0) {
            type = SquareType::Start;
        } else if (i % 7 != 0) {
            type = types[nextType++];
        }
        board.push_back(makeSquare(type, names[i]));
    }
    return board;
}

}  // namespace florin
