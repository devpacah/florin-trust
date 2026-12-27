#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "logger.h"

namespace florin {

// Serves the page and its game to a browser on this computer only.
class WebServer {
public:
    // A fixed seed repeats the same game; without one every game is different.
    WebServer(Logger logger, std::optional<std::uint32_t> seed);
    ~WebServer();
    WebServer(const WebServer&) = delete;
    WebServer& operator=(const WebServer&) = delete;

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
