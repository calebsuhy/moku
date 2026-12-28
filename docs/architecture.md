# Architecture

Each module knows about one thing, and only `main.c` and `render.c` use raylib. Everything else can be tested without a window.

| Module | What it does | Uses |
| --- | --- | --- |
| `grid` | converts between pixels and board points | |
| `board` | one position: legal moves, captures, simple ko, and a Zobrist hash | |
| `arena` | hands out memory that is all freed at once | |
| `tree` | a game with its variations, superko, and the position on screen | `board`, `arena` |
| `render` | draws the board, stones, and status line | `grid`, `board`, `tree` |
| `main` | reads input, changes the tree, and draws each frame | all of them |

## The game tree

A node is one move and the full board after it. Nodes link to their parent, first child, and next sibling, so the first child is always the main line and its siblings are the variations. Storing the board in every node costs about 500 bytes each, but moving around the game is only a pointer change.

Nodes come from the tree's arena. Nothing in a game is freed on its own, so closing a game frees a few blocks instead of walking the tree.

## Superko

The board only knows simple ko, since it can't see earlier positions. The tree compares the hash of each new position with every position back to the root.

## Cells

A board has a ring of border cells around it, so checking a neighbor never needs a bounds check. The cell for a column and row is `(row + 1) * stride + col + 1`, where `stride` is the board size plus 2.
