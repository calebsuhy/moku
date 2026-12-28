# moku

A Go analysis board for KataGo, written in C with raylib.

moku is early. You can play out a game with variations, and open and save SGF files. It starts KataGo in the background, and analysis on the board is next.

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

## Keys

| Key | Action |
| --- | --- |
| Click | play a stone |
| P | pass |
| Left, Right | back and forward one move |
| Up, Down | previous and next variation |
| Home, End (Fn+Left, Fn+Right on a Mac) | start and end of the game |
| S | new game on the next board size: 19x19, 9x9, or 13x13 |
| K | restart KataGo |
| Ctrl+O | reload the file, or `game.sgf` if none was given |
| Ctrl+S | save to that file, unless that would erase another game |

On a Mac, Cmd works in place of Ctrl.

## Code

[docs/architecture.md](docs/architecture.md) explains how the code is laid out.

## License

MIT. The DejaVu font in `assets/fonts` has its own license next to it.
