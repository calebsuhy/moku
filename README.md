# moku

A Go analysis board for KataGo, written in C with raylib.

moku is early. You can play out a game with variations, and open and save SGF files. KataGo shows its suggested moves on the board, how it expects play to go, and who is likely to get which territory. It can also go over a whole game and list the biggest mistakes. The panel beside the board has the game's details, the suggestions as a table, the variations, and a comment for each move. Its Edit tab changes the game. When a game is over, moku counts it.

## Building

You need a C compiler, make, pkg-config, and raylib 6.

macOS:

```sh
brew install raylib pkgconf
make
```

Arch Linux:

```sh
sudo pacman -S raylib
make
```

Then run `./moku`, or `./moku game.sgf` to open a game. On Linux, choosing files in a window needs `zenity` or `kdialog`.

moku works without KataGo, but it's the point of the program. On a Mac, `brew install katago` is enough, since moku finds it and the network that comes with it. Anywhere else, choose the files in the settings, or give them for one run:

```sh
./moku --katago path/to/katago --model path/to/network.bin.gz --config path/to/analysis.cfg --human path/to/humanv0.bin.gz game.sgf
```

`--katago` can be left out if `katago` is on your `PATH`. If KataGo stops, the reason is printed in the terminal.

`make test` runs the tests, which don't need raylib or a display.

## Analysis

KataGo looks at the position on screen and stops after 1,000 visits, which can be changed in the settings. Each move it suggests shows the chance that the player to move wins, and below that how many points the move loses compared to the best one, which has a dark ring. A white ring is around the move that comes next in the game, or letters when there are several. Hover over a suggestion, on the board or in the table, to see how KataGo expects play to go from there, unless "Lines" is off.

The bar at the top of the panel shows each player's chance of winning, and below it is who is ahead by how much. Komi and rules come from the game file, or are 6.5 and Japanese when it doesn't say.

## The panel

Click a move in the tree to go to it, and scroll to see the rest. Click the comment to write in it, and press Escape or click anywhere else when you are done. Keys go to the comment until then. Ctrl+S saves comments with the game.

The panel is hidden when the window is too small for it.

Chinese, Japanese, and Korean text shows as question marks in files that aren't in UTF-8, which many older ones aren't, but is saved as it was.

## Editing

The Edit tab puts stones, marks, letters, and numbers on the board, chooses who plays next, moves and deletes variations, and changes the names, komi, and result. Clicking a stone or a mark again with the same tool takes it away.

Stones placed after a move, or before moves that are already there, start a new variation, so the moves of the game stay as they were.

Undo takes back moves, stones, marks, and changes to variations. It leaves comments and the game info alone.

## Playing against KataGo

The Play tab starts a new game, or one from the position on screen. While you play, what KataGo thinks is hidden, unless you turn on "Show analysis" or press Space. Taking a move back keeps it as a variation. When both players pass, moku says that the game is over, and counts it.

With "Stop me when a move loses", moku stops after a bad move. You can look at how KataGo would answer it, look at a better move, try again, or keep it. Either way, the move is marked as a bad one in the game, with a red ring on the board and in the tree.

To play at a rank from 20 kyu to 9 dan, KataGo needs a second network that has learned from games between people. It is a download of 99 MB, which goes next to moku's settings. On a Mac:

```bash
mkdir -p ~/"Library/Application Support/moku"
```

```bash
curl -L -o ~/"Library/Application Support/moku/b18c384nbt-humanv0.bin.gz" https://github.com/lightvector/KataGo/releases/download/v1.15.0/b18c384nbt-humanv0.bin.gz
```

On Linux, use `~/.config/moku` instead. Then restart moku, or press K. Without this network, KataGo only plays at full strength. The ranks are approximate: it picks moves that players of that rank would often make, without reading ahead.

## Reviewing a game

The Review tab has KataGo look at every move of the variation on screen. The graph shows Black's win rate and who was ahead by how much, with a red dot on each of the biggest mistakes, and the list below it shows what was played and what KataGo would have played. Click a mistake to go to the position before it, or the graph to go to any move. The graph scrolls sideways, and "Whole game" fits all of it in at once. You can keep looking around the game while the review runs. Play a different move to try a variation: the graph shows its win rate next to the game's, and "Back to the game" returns to where you left it.

More depth takes longer, and finds smaller mistakes. The times are based on how fast KataGo has been on this computer.

A quick look at a move can be off by a few points, so "Double-check the biggest mistakes" gives those a closer look at the end. Until then, their numbers have a ~. A closer look can also show that a move wasn't so bad after all, or turn up another one, so the list can still change. If some are left with a ~ when the review ends, start it again to continue.

The list also has the moves you took back after moku stopped you during a game, since those are mistakes too. They don't count in the points lost, and "Include moves I took back" leaves them out.

The + next to a mistake makes a [puzzle](#puzzles) from it, and turns into a tick once you have it. KataGo first takes a closer look at every move that may be correct, which takes a few seconds. If the move from the game turns out to be about as good as the best one, there is no puzzle.

"Add the worst" does this for the mistakes in the list, up to 5 for each game. It skips the ones that lost less than 5 points, have more than three correct moves, or have the same best move as another one. The settings have both numbers.

A review is saved in the game's file, with everything KataGo found, so it is all there when you open the game again. This makes the file larger, and other programs skip it. If the game was changed somewhere else, moku ignores the numbers that no longer fit.

## Puzzles

The Puzzles tab has your sets of puzzles. Add one with "Add set", or drop a game file there, or a folder of them, which becomes one set. Sets are ordinary SGF files with a game for each puzzle. moku keeps its own copies in the `puzzles` folder next to its settings.

Play the whole line: moku answers from the file until the puzzle is solved. After a wrong move, it plays the reply that punishes it, if the file has one. "Try again" takes back only that move, and "Show the solution" plays the correct line from there. Your game stays as it is in the meantime, and is back when you switch to another tab.

moku finds the solution by the marks that most files use, which are "Correct" or "RIGHT" in a comment, or the `TE` property. When a puzzle has none, its first line counts as the solution, and moku says so.

Each set shows how many of its puzzles you have solved, and opens where you left off. "Overview" shows all of its puzzles, which ones you solved or missed, and opens the one you click. The button with three dots clears your progress in a set, or removes it. Removing deletes moku's copy, but keeps your progress in case you add the set again.

"Practice" gives you puzzles from the ticked sets, which are the ones you have started unless you choose otherwise: first the ones you missed that are due again, then new ones. You can choose how many, and only one of the two kinds. "All due" gives you every missed puzzle that is due and no new ones. It hides which set a puzzle is from, and flips and rotates the board at random, so you have to read instead of remember. Only the first try counts. A missed puzzle comes back after 1 day, and then after 3, 7, 14, and 30 days, as long as you get it right.

The settings have those days, the speed of replies and solutions, and a button that clears all progress. moku keeps your progress in `progress.txt` next to its settings.

The ones from your own games go in a set called "My mistakes". You only have to find one move, and every move within a point of the best is correct. A move that loses less than 3 points doesn't count as a miss, so you can try again. After any other, moku says how many points it loses. "Show the solution" also plays how KataGo expects the game to go on. If a puzzle isn't a good one, "Remove puzzle" takes it out, and only the + adds it again.

You can also make your own in the Edit tab. "Puzzle" there has what you need:

1. Go to the position where the puzzle starts. Put the stones there yourself, or use one from a game.
2. Play the solution, and mark its last move as "Correct". Add other moves as variations, with the replies that show why they don't work. They count as wrong, and are red in the tree, except the ones you mark as "Close". A move that isn't in the puzzle at all is wrong too.
3. Write a comment at the start for the question, and on any move for what to say after it.
4. Go back to the start, choose a set or type the name of a new one, and click "Add puzzle".

A puzzle from a game leaves out the names, and what comes more than 10 moves after a line leaves the solution. Sets you make are in the same `puzzles` folder, so you can share the file.

[Go Game Guru's weekly problems](https://github.com/gogameguru/go-problems) are a good set to start with: 420 problems in three levels. Download them, and drop the `easy`, `intermediate`, and `hard` folders on the tab.

## Counting

After two passes, or with the Count button, moku shows which stones KataGo thinks are dead, whose each point is, and the score. Click stones to switch them between dead and alive, and click an empty area to leave it out or count it again.

A final count only includes areas that one color has closed off, and Accept puts its result in the game. Counting a variation leaves that result alone. An estimate also includes KataGo's guess for the open areas, which is why it can't be saved. moku starts with a final count when both players have passed, or at the end of a game whose file has a result in points, and with an estimate anywhere else. You can always switch.

Territory and captures count under Japanese and Korean rules, and stones and territory under the others. Points in a seki are nobody's when KataGo sees it that way. Without KataGo, every stone starts out alive.

## Files and settings

Use the buttons at the top to start, open, and save games, or drag a file onto the window. moku asks before unsaved changes are lost. If a file has several games, only the first one is opened, and saving asks for a new file so the others are kept.

Stones, passes, and the win rate move for a moment when something changes, and a stone makes a sound when it is played. Both can be turned off in the settings.

The settings are in `~/Library/Application Support/moku/settings.json` on a Mac and in `~/.config/moku/settings.json` on Linux. Deleting that file brings back the defaults.

## Keys

| Key | Action |
| --- | --- |
| Click | play a stone |
| P | pass |
| C | count the score, and switch between an estimate and a final count |
| Enter, Escape | save the result of a final count, or close the count |
| Left, Right | back and forward one move |
| Up, Down | previous and next variation |
| Home, End (Fn+Left, Fn+Right on a Mac) | start and end of the game |
| S | new game on the next board size: 19x19, 9x9, or 13x13 |
| Escape | leave the comment or close a window |
| Space | hide and pause the analysis, or bring it back; during a game, it only hides it |
| T | show or hide territory |
| K | restart KataGo |
| Ctrl+Z, Ctrl+Shift+Z | undo, and redo |
| Backspace | delete the move and everything after it, in the Edit tab |
| Ctrl+N | new game |
| Ctrl+O | open a file |
| Ctrl+S, Ctrl+Shift+S | save, and save as |
| Ctrl+, | settings |

On a Mac, Cmd works in place of Ctrl.

## Code

[docs/architecture.md](docs/architecture.md) explains how the code is laid out.

## License

MIT. The fonts in `assets/fonts`, Inter and Droid Sans Fallback, have their own licenses next to them, and so do cJSON and raygui in `third_party`, inside their source.
