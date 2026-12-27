#pragma once

#include <cstddef>
#include <string>

#include "game.h"

namespace florin {

// Text as a quoted JSON string.
std::string jsonString(const std::string& text);

// Everything the page needs. Only the newest events are included.
std::string gameToJson(const Game& game, long version, std::size_t maxEvents = 80);

}  // namespace florin
