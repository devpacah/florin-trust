#pragma once

#include <string>

#include "game.h"

namespace florin {

// One English sentence for an event, used by both the page and the log file.
std::string describe(const Game& game, const Event& event);

}  // namespace florin
