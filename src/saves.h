#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "session.h"

namespace florin {

// One file per saved game, in one folder. "auto" is the game played last; the
// others are numbered.
class SaveFolder {
public:
    struct Entry {
        std::string id;
        SavedGame game;
    };

    // An empty path means that games cannot be saved.
    explicit SaveFolder(std::filesystem::path path) : path_(std::move(path)) {}

    bool enabled() const { return !path_.empty(); }

    // The usual place for a program's data on this system, or empty if unknown.
    static std::filesystem::path defaultPath();

    // Newest first, the automatic one before all others. Skips unreadable files.
    std::vector<Entry> list() const;
    // These throw std::runtime_error with a message for the player.
    SavedGame read(const std::string& id) const;
    void write(const std::string& id, const SavedGame& game) const;
    std::string writeNew(const SavedGame& game) const;
    void remove(const std::string& id) const;

private:
    std::filesystem::path file(const std::string& id) const;
    std::filesystem::path path_;
};

std::string toText(const SavedGame& game);
// Nothing if the text is not a complete saved game.
std::optional<SavedGame> fromText(const std::string& text);

}  // namespace florin
