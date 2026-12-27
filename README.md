# Florin Trust

A property trading game for one player against one to five computer players. The rules are written in C++17, and the board opens in your web browser. Nothing leaves your computer.

## Build and run

You need CMake 3.16 or newer and a C++17 compiler.

```bash
cmake -S . -B build
cmake --build build --config Release
```

Then start `build/florin-trust` (with Visual Studio: `build\Release\florin-trust.exe`). The game opens in your browser. Use **Menu > Quit** or Ctrl+C to stop it.

## Rules of the Quick game

- 28 squares: the start, 3 rest corners and 24 properties in random order.
- The highest dice roll goes first; ties roll again.
- Everyone starts with 100 florins, plus 20 for each place later in the turn order. This makes up for the first players claiming squares early.
- Passing or landing on the start pays 20 florins.
- Land on a free property to buy it. Land on it again to build a house, and again for a hotel.
- Landing on another player's property costs rent. Houses and hotels raise it.
- A player who cannot pay gives up their remaining cash and goes bankrupt. Their properties become free.
- The last player left wins. If the rounds run out first, the highest total wins: cash plus the price paid for the properties and buildings still owned. Ties share the win.

| Property | Count | Price | House | Hotel | Rent, empty | Rent, house | Rent, hotel |
|---|---|---|---|---|---|---|---|
| Economy | 8 | 6 | 3 | 3 | 3 | 9 | 18 |
| Standard | 10 | 10 | 5 | 5 | 5 | 15 | 30 |
| Luxury | 6 | 20 | 10 | 10 | 10 | 30 | 60 |

Computer players buy and build whenever they keep at least 30 florins.

## Settings

The menu lets you choose your name, 2 to 6 players, 2 to 1000 rounds and an optional game code. The same code with the same settings and choices repeats the same game. The code of the current game is shown in the menu and in the log.

## Options

| Option | Effect |
|---|---|
| `--port N` | Use a fixed port instead of a free one |
| `--no-browser` | Only print the address |
| `--log FILE` | Log file (default: `florin-trust.log` in the current folder, replaced at each start) |
| `--seed N` | Use this game code for every game that has no code of its own |
| `--simulate N` | Play N computer-only games without the page and print a summary |
| `--rounds N` | Rounds per simulated game, 2 to 1000 |
| `--players N` | Players per simulated game, 2 to 6 |

## Tests

```bash
ctest --test-dir build -C Release --output-on-failure
```

With GCC or Clang, `-DFLORIN_SANITIZE=ON` adds memory and undefined-behaviour checks. `.github/workflows/build.yml` builds and tests on Linux, Windows and macOS. Start it by hand from the Actions tab on GitHub.

## How the code is organised

| Files | Purpose |
|---|---|
| `src/random`, `src/board`, `src/game` | The rules. They show nothing and ask nothing |
| `src/event_text` | One English sentence for each game event |
| `src/session`, `src/logger`, `src/json` | The current game, its log file and its data for the page |
| `src/web_server`, `src/main` | Local web server and program options |
| `web/` | The page. It is compiled into the program |
| `tests/` | Rule, full-game and server tests |

## Known limitations

- The first player still has a small advantage: about 30% of wins with four equal players, instead of 25%.
- Most games are decided by the round limit, not by the last player standing.
- Computer players all use the same strategy.
- Games cannot be saved. Reloading the page is safe, but quitting the program ends the game.
- One game runs at a time.

## Credits

Made by devpacah, as a rewrite of an earlier university project.

Third-party code, both under the MIT licence: [cpp-httplib](https://github.com/yhirose/cpp-httplib) 0.73.0 and, for tests only, [doctest](https://github.com/doctest/doctest) 2.5.3.
