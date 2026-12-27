#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "logger.h"

namespace florin {

// Serves the page and its game to a browser on this computer only.
class WebServer {
public:
    // A fixed seed repeats the same game; without one every game is different.
    // Without a folder for saved games, saving is off.
    WebServer(Logger logger, std::optional<std::uint32_t> seed, std::filesystem::path saves = {});
    ~WebServer();
    WebServer(const WebServer&) = delete;
    WebServer& operator=(const WebServer&) = delete;

    // Used unless another one is chosen, so that the address is always the same.
    static constexpr int usualPort = 18450;
    // Whether this game already answers at a port, started by another program.
    static bool runningAt(int port);

    // Port 0 picks a free one. Returns the port, or nothing if it is taken.
    std::optional<int> bind(int port);
    // Runs until stop() is called or the page asks to quit.
    void run();
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace florin
