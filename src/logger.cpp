#include "logger.h"

#include <string>

#include "event_text.h"

namespace florin {

void Logger::startGame(const std::string& title) {
    written_ = 0;
    if (file_.is_open()) {
        file_ << "=== " << title << " ===\n";
    }
}

void Logger::write(const Game& game) {
    for (; written_ < game.events().size(); ++written_) {
        const Event& event = game.events()[written_];
        if (event.type == EventType::RoundStarted) {
            file_ << '\n';
        }
        file_ << describe(game, event) << '\n';
    }
    file_.flush();
}

}  // namespace florin
