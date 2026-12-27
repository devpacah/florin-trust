#include "board.h"

#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace florin {

void Square::release() {
    owner.reset();
    level = 0;
    mortgaged = false;
}

Square makeSquare(SquareType type, std::string name) {
    Square square;
    square.name = std::move(name);
    square.type = type;
    const auto setPrices = [&square](int price, int buildPrice, std::vector<int> rents) {
        square.price = price;
        square.buildPrice = buildPrice;
        square.rents = std::move(rents);
    };
    switch (type) {
        case SquareType::Economy: setPrices(6, 3, {6, 18, 36}); break;
        case SquareType::Standard: setPrices(10, 5, {10, 30, 60}); break;
        case SquareType::Luxury: setPrices(20, 10, {20, 60, 120}); break;
        case SquareType::Gate:
            setPrices(200, 0, {25, 50, 100, 200});
            square.group = 8;
            break;
        case SquareType::Utility:
            setPrices(150, 0, {4, 10});
            square.group = 9;
            break;
        case SquareType::Start:
        case SquareType::Rest:
        case SquareType::Street:
        case SquareType::Tax:
        case SquareType::Fortune:
        case SquareType::Council:
        case SquareType::Prison:
        case SquareType::Arrest: break;
    }
    return square;
}

Board makeQuickBoard(Random& random) {
    static const std::array<const char*, 28> names{"H8", "H7", "H6", "H5", "H4", "H3", "H2", "H1", "G1", "F1",
                                                   "E1", "D1", "C1", "B1", "A1", "A2", "A3", "A4", "A5", "A6",
                                                   "A7", "A8", "B8", "C8", "D8", "E8", "F8", "G8"};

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
        SquareType type = SquareType::Rest;
        if (i == 0) {
            type = SquareType::Start;
        } else if (i % 7 != 0) {
            type = types[nextType++];
        }
        board.push_back(makeSquare(type, names[i]));
    }
    return board;
}

Board makeStandardBoard() {
    const auto street = [](int group, std::string name, int price, int buildPrice, std::vector<int> rents) {
        Square square = makeSquare(SquareType::Street, std::move(name));
        square.group = group;
        square.price = price;
        square.buildPrice = buildPrice;
        square.rents = std::move(rents);
        return square;
    };
    const auto tax = [](std::string name, int amount) {
        Square square = makeSquare(SquareType::Tax, std::move(name));
        square.price = amount;
        return square;
    };
    const auto gate = [](std::string name) { return makeSquare(SquareType::Gate, std::move(name)); };
    const auto utility = [](std::string name) { return makeSquare(SquareType::Utility, std::move(name)); };

    return {
        makeSquare(SquareType::Start, "Start"),
        street(0, "Tanner Lane", 60, 50, {2, 10, 30, 90, 160, 250}),
        makeSquare(SquareType::Council, "Council"),
        street(0, "Dyer Lane", 60, 50, {4, 20, 60, 180, 320, 450}),
        tax("Tithe", 200),
        gate("River Gate"),
        street(1, "Weaver Row", 100, 50, {6, 30, 90, 270, 400, 550}),
        makeSquare(SquareType::Fortune, "Fortune"),
        street(1, "Cobbler Row", 100, 50, {6, 30, 90, 270, 400, 550}),
        street(1, "Potter Row", 120, 50, {8, 40, 100, 300, 450, 600}),
        makeSquare(SquareType::Prison, "Prison"),
        street(2, "Olive Court", 140, 100, {10, 50, 150, 450, 625, 750}),
        utility("Aqueduct"),
        street(2, "Vine Court", 140, 100, {10, 50, 150, 450, 625, 750}),
        street(2, "Fig Court", 160, 100, {12, 60, 180, 500, 700, 900}),
        gate("Market Gate"),
        street(3, "Scribe Way", 180, 100, {14, 70, 200, 550, 750, 950}),
        makeSquare(SquareType::Council, "Council"),
        street(3, "Painter Way", 180, 100, {14, 70, 200, 550, 750, 950}),
        street(3, "Mason Way", 200, 100, {16, 80, 220, 600, 800, 1000}),
        makeSquare(SquareType::Rest, "Piazza"),
        street(4, "Velvet Hill", 220, 150, {18, 90, 250, 700, 875, 1050}),
        makeSquare(SquareType::Fortune, "Fortune"),
        street(4, "Satin Hill", 220, 150, {18, 90, 250, 700, 875, 1050}),
        street(4, "Silk Hill", 240, 150, {20, 100, 300, 750, 925, 1100}),
        gate("Castle Gate"),
        street(5, "Amber Walk", 260, 150, {22, 110, 330, 800, 975, 1150}),
        street(5, "Coral Walk", 260, 150, {22, 110, 330, 800, 975, 1150}),
        utility("Foundry"),
        street(5, "Pearl Walk", 280, 150, {24, 120, 360, 850, 1025, 1200}),
        makeSquare(SquareType::Arrest, "Arrest"),
        street(6, "Stag Square", 300, 200, {26, 130, 390, 900, 1100, 1275}),
        street(6, "Falcon Square", 300, 200, {26, 130, 390, 900, 1100, 1275}),
        makeSquare(SquareType::Council, "Council"),
        street(6, "Lion Square", 320, 200, {28, 150, 450, 1000, 1200, 1400}),
        gate("Sea Gate"),
        makeSquare(SquareType::Fortune, "Fortune"),
        street(7, "Banker Hall", 350, 200, {35, 175, 500, 1100, 1300, 1500}),
        tax("Silk Tax", 100),
        street(7, "Regent Hall", 400, 200, {50, 200, 600, 1400, 1700, 2000}),
    };
}

}  // namespace florin
