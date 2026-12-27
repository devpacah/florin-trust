#pragma once

#include <cstddef>
#include <fstream>
#include <string>

#include "game.h"

namespace florin {

// Writes every game event to a text file.
class Logger {
public:
    Logger() = default;  // writes nothing
    explicit Logger(const std::string& path) : file_(path) {}

    bool ready() const { return file_.is_open() && file_.good(); }
    void startGame(const std::string& title);
    // Writes the events added since the last call.
    void write(const Game& game);

private:
    std::ofstream file_;
    std::size_t written_ = 0;
};

}  // namespace florin
