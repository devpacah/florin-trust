# Florin Trust

A property trading game for 2 to 6 players: people sharing one computer, computer players, or both. Play on a small Quick board or a 40-square Standard board. The rules are written in C++17, and the board opens in your web browser. Nothing leaves your computer.

![The Standard board during a game between two people and two computers](docs/board.png)

## Download

Players need no compiler: get the file for your system from **Releases**, unpack it and read `HOW_TO_PLAY.txt`. The program is not signed, so Windows and macOS warn you the first time.

## Build and run

You need CMake 3.16 or newer and a C++17 compiler.

```bash
cmake -S . -B build
cmake --build build --config Release
```

Then start `build/florin-trust` (with Visual Studio: `build\Release\florin-trust.exe`). The game opens in your browser. Use **Menu > Quit** or Ctrl+C to stop it.

The address is always `http://127.0.0.1:18450/`, so you can bookmark it. It works while the program is running. Starting the program again opens the game that is already running. Quit also closes the tab if your browser allows it.

## Rules of the Quick game

- 28 squares: the start, 3 rest corners and 24 properties in random order.
- The highest dice roll goes first; ties roll again.
- Everyone starts with 100 florins, plus 20 for each place later in the turn order. This makes up for the first players claiming squares early.
- Passing or landing on the start pays 5 florins.
- Land on a free property to buy it. Land on it again to build a house, and again for a hotel.
- Landing on another player's property costs rent. Houses and hotels raise it.
- A player who cannot pay gives up their remaining cash and goes bankrupt. Their properties become free.
- The last player left wins. If the rounds run out first, the highest total wins: cash plus the price of the properties and buildings still owned. Ties share the win.

| Property | Count | Price | House | Hotel | Rent, empty | Rent, house | Rent, hotel |
|---|---|---|---|---|---|---|---|
| Economy | 8 | 6 | 3 | 3 | 6 | 18 | 36 |
| Standard | 10 | 10 | 5 | 5 | 10 | 30 | 60 |
| Luxury | 6 | 20 | 10 | 10 | 20 | 60 | 120 |

## Rules of the Standard game

The turn order, the start square, buying and the winner work as in the Quick game. These rules are different:

- 40 squares in a fixed order: 22 streets in 8 colour groups, 4 gates, 2 utilities, 2 taxes, 6 card squares and the 4 corners.
- Everyone starts with 1500 florins. Passing or landing on the start pays 200.
- **Auctions:** a property that its visitor does not buy goes to the highest bidder. Everyone may bid, also the visitor. Each bid is at least 10 higher than the last one.
- **Trading:** before you roll, you can offer another player any mix of properties, prison cards and money. Computers make offers too. A street cannot be traded while its group has buildings.
- **Groups:** owning every street of a colour doubles the rent on its empty streets, and lets you build before you roll. Build evenly: no street may be more than one building ahead of its group. After four houses comes a hotel.
- The bank has 32 houses and 12 hotels. A hotel gives four houses back.
- **Mortgages:** before you roll you can mortgage a property for half its price. It charges no rent until you pay it off, which costs 10% more. A group with a mortgaged street cannot be built on.
- **Selling buildings:** you get half of what they cost, and sell as evenly as you build. If the bank has too few houses to replace a hotel, all buildings of that group are sold together.
- **Debts:** if you owe more than you have, you must sell or mortgage first. If even that is not enough, you are bankrupt. Your money, properties and prison cards go to the player you owe. If you owe the bank, your properties are auctioned.
- Gates cost 200 and charge 25, 50, 100 or 200, depending on how many the owner has.
- Utilities cost 150 and charge 4 times the dice, or 10 times if one player owns both.
- The Tithe costs 200 and the Silk Tax 100.
- **Doubles** give another roll. The third double in a row leads to prison.
- **Prison:** the Arrest square, some cards and the third double send you there, without passing the start. To leave, pay 50, use a card or roll a double. After the third failed roll you must pay. You still collect rent, bid and trade.
- **Cards:** Fortune and Council have 16 cards each. If a card makes the others pay you, a player with too little money gives what they have.

Select a street on the board to see its price and rents.

## House rules

Open **House rules** in the menu to change these. Choosing a board sets its usual values.

| Rule | Quick | Standard |
|---|---|---|
| Starting money, 10 to 10000 florins | 100 | 1500 |
| Auction what nobody buys | Off | On |
| Double pay for landing exactly on the start | Off | Off |
| Trading | Not available | On |
| Taxes and fines wait on the Piazza | Not available | Off |

On the Quick board, each place later in the turn order adds a fifth of the starting money, and bids rise by at least 1 florin instead of 10. With 200 florins or more, the round limit decides most Quick games. With much less than 100, the last players have an advantage.

With the last rule, everything players pay the bank for taxes, prison and cards goes into a pot. Whoever lands on the Piazza takes it. Without trading, colour groups are rarely completed, so about two in three Standard games last until round 100.

## Computer levels

| Level | Behaviour |
|---|---|
| Easy | Buys or builds a quarter of the time, and spends down to its last florin |
| Normal | Buys or builds about half of the time, and keeps a reserve |
| Hard | Always buys or builds, and keeps a reserve |

The reserve is 30 florins on the Quick board and 100 on the Standard board. All levels judge bids and trades the same way: complete groups are worth more, and helping a rival counts against a trade.

## Settings

The menu lets you choose the board, how many people play and their names, 2 to 6 players in total, the computer level, 2 to 1000 rounds, [house rules](#house-rules) and an optional game code. The same code with the same settings and choices repeats the same game. The code of the current game is shown in the menu and in the log.

## Playing

- When several people play, the message in the middle of the board says whose turn it is. Pass the mouse.
- The squares of an auction, an offer or a debt are ringed, and the rest of the board fades:

  ![A computer offers a trade: the three properties are ringed on the board](docs/trade.png)

- Select a square to see its rents and what you can do with it. Point at a player or a line of the history to see the squares it is about.
- **Statistics**, at the end of a game, shows everybody's total round by round, the rents, and the best squares:

  ![Statistics: a table of the players and a chart of their totals](docs/statistics.png)

## Saved games

The game you are playing is saved automatically, so you can close the program and choose **Continue your last game** later. **Saved games** keeps as many other games as you like. Starting a new game replaces the automatic save.

Games are saved in your folder for program data: `~/.local/share/florin-trust` on Linux, `~/Library/Application Support/Florin Trust` on macOS and `%APPDATA%\Florin Trust` on Windows. A saved game holds the game code, the settings and every move. Loading plays the moves again, so damaged files are refused. A version of the game with other rules or other computer players also refuses older saves.

## Options

| Option | Effect |
|---|---|
| `--port N` | Use another port. The usual one is 18450, or a free one if another program uses it |
| `--no-browser` | Only print the address |
| `--log FILE` | Log file (default: `florin-trust.log` beside the saved games, replaced at each start) |
| `--saves FOLDER` | Where games are saved |
| `--seed N` | Use this game code for every game that has no code of its own |
| `--simulate N` | Play N computer-only games without the page and print a summary |
| `--rounds N` | Rounds per simulated game, 2 to 1000 |
| `--players N` | Players per simulated game, 2 to 6 |
| `--standard` | Simulate the Standard board instead of the Quick one |
| `--level NAME` | Computer level when simulating: `easy`, `normal` or `hard` |

## Tests

```bash
ctest --test-dir build -C Release --output-on-failure
```

With GCC or Clang, `-DFLORIN_SANITIZE=ON` adds memory and undefined-behaviour checks. The code is formatted with `clang-format`, using `.clang-format`. `.github/workflows/build.yml` builds and tests on Linux, Windows and macOS. Start it by hand from the Actions tab on GitHub.

## Making a release

1. Change `VERSION` in `CMakeLists.txt`, commit and push.
2. Start **Prepare release** from the Actions tab. It builds and tests the downloads for Windows, macOS and Linux, and puts them in a draft release.
3. Check the draft under Releases, and publish it.

## How the code is organised

| Files | Purpose |
|---|---|
| `src/random`, `src/board`, `src/cards`, `src/game` | The rules. They show nothing and ask nothing |
| `src/cpu` | The decisions of computer players |
| `src/moves` | Moves written as text, used by the page and by saved games |
| `src/event_text` | One English sentence for each game event |
| `src/session`, `src/saves` | The current game, and the folder of saved games |
| `src/statistics` | What happened in a finished game |
| `src/logger`, `src/json` | The log file, and the data for the page |
| `src/web_server`, `src/main` | Local web server and program options |
| `web/` | The page. It is compiled into the program |
| `packaging/` | Texts for players, added to the downloads |
| `tests/` | Rule, full-game and server tests |

## Known limitations

- The round limit decides about one in five Quick games with four Hard players. Most end by themselves after about 40 of the 50 rounds. Standard games usually take 40 to 65 rounds, so the menu suggests 100.
- When mortgaged property changes hands, the new owner pays no interest until paying it off.
- While you raise money for a debt, you cannot trade.
- One game runs at a time.

## Licence

Florin Trust is free software under the [GNU General Public License](LICENSE), version 3 or any later version. You may use, change and share it. If you pass on a changed version, it must stay under the same licence, with its source code. It comes without any warranty.

## Credits

Copyright (C) 2026 devpacah. A rewrite of an earlier university project.

Third-party code, both under the MIT licence, which can be combined with the GPL: [cpp-httplib](https://github.com/yhirose/cpp-httplib) 0.73.0 and, for tests only, [doctest](https://github.com/doctest/doctest) 2.5.3.
