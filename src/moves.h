#pragma once

#include <string>

#include "game.h"

namespace florin {

// Makes a move written as text, for example "bid 120" or "cpu" for a computer's
// move. The page, the saved games and the simulation all use this. Throws
// std::logic_error if the text is wrong or the move is not allowed.
void applyMove(Game& game, const std::string& move);

}  // namespace florin
