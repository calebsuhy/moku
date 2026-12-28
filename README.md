# moku

A Go analysis board for KataGo, written in C with raylib.

moku is early. You can play out a game with variations, and open and save SGF files. KataGo shows its suggested moves on the board, how it expects play to go, and who is likely to get which territory. The panel beside the board has the game's details, the suggestions as a table, the variations, and a comment for each move.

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

Then run `./moku`, or `./moku game.sgf` to open a game.

moku works without KataGo, but it's the point of the program. On a Mac, `brew install katago` is enough, since moku finds it and the network that comes with it. Anywhere else, say where the files are:

```sh
./moku --katago path/to/katago --model path/to/network.bin.gz --config path/to/analysis.cfg game.sgf
```

`--katago` can be left out if `katago` is on your `PATH`. If KataGo stops, the reason is printed in the terminal.

`make test` runs the tests, which don't need raylib or a display.

## Analysis

KataGo looks at the position on screen and stops after 1,000 visits. Each move it suggests shows the chance that the player to move wins, and below that how many points the move loses compared to the best one, which has a dark ring. Hover over a suggestion, on the board or in the table, to see how KataGo expects play to go from there, unless "Lines" is off.

The bar at the top of the panel shows each player's chance of winning, and below it is who is ahead by how much. Komi and rules come from the game file, or are 6.5 and Japanese when it doesn't say.

## The panel

Click a move in the tree to go to it, and scroll to see the rest. Click the comment to write in it, and press Escape or click anywhere else when you are done. Keys go to the comment until then. Ctrl+S saves comments with the game.

The panel is hidden when the window is too small for it.

Chinese, Japanese, and Korean text shows as question marks for now, but is saved as it was.

## Keys

| Key | Action |
| --- | --- |
| Click | play a stone |
| P | pass |
| Left, Right | back and forward one move |
| Up, Down | previous and next variation |
| Home, End (Fn+Left, Fn+Right on a Mac) | start and end of the game |
| S | new game on the next board size: 19x19, 9x9, or 13x13 |
| Space | hide and pause the analysis, or bring it back |
| T | show or hide territory |
| K | restart KataGo |
| Ctrl+O | reload the file, or `game.sgf` if none was given |
| Ctrl+S | save to that file, unless that would erase another game |

On a Mac, Cmd works in place of Ctrl.

## Code

[docs/architecture.md](docs/architecture.md) explains how the code is laid out.

## License

MIT. The DejaVu font in `assets/fonts` has its own license next to it, and so do cJSON and raygui in `third_party`, inside their source.
