# moku

A Go analysis board for KataGo, written in C with raylib.

moku is early. You can play out a game with variations on 9x9, 13x13, and 19x19 boards. KataGo analysis is next.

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

Then run `./moku`.

`make test` runs the tests, which don't need raylib or a display.

## Keys

| Key | Action |
| --- | --- |
| Click | play a stone |
| P | pass |
| Left, Right | back and forward one move |
| Up, Down | previous and next variation |
| Home, End | start and end of the game |
| S | new game on the next board size |

## Code

[docs/architecture.md](docs/architecture.md) explains how the code is laid out.

## License

MIT. The DejaVu font in `assets/fonts` has its own license next to it.
