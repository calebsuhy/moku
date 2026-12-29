# Architecture

Each module knows about one thing, and only `main.c`, `art.c`, `font.c`, `sound.c`, `render.c`, `ui.c`, `panel.c`, `report.c`, `match.c`, `shelf.c`, and `menu.c` use raylib. Everything else can be tested without a window.

| Module | What it does | Uses |
| --- | --- | --- |
| `grid` | converts between pixels and board points | |
| `board` | one position: legal moves, captures, simple ko, and a Zobrist hash | |
| `arena` | hands out memory that is all freed at once | |
| `tree` | a game with its variations, superko, and the position on screen | `board`, `arena` |
| `setup` | edits a position by hand: stones, whose turn it is, and marks | `tree`, `board`, `puzzle`, `sgf` |
| `io` | reads a whole file, and replaces one safely | |
| `rules` | rules and komi as game files give them | `tree` |
| `saved` | turns KataGo's numbers for a position into text for the game's file and back | `analysis`, `rules`, `tree`, `arena` |
| `sgf` | reads a game file into a tree and writes it back | `saved`, `tree`, `board`, `arena`, `io` |
| `process` | runs another program with pipes to its input and from its output | |
| `engine` | runs KataGo and trades lines of text with it | `process` |
| `analysis` | asks KataGo about one position at a time and keeps its answers in the tree | `engine`, `rules`, `tree`, `board`, `grid` |
| `play` | the rules of a game against KataGo: whose turn it is, which move it makes, and when to stop the player | `analysis`, `setup`, `sgf`, `tree` |
| `review` | decides what KataGo looks at to review a game, and finds the mistakes | `analysis`, `sgf`, `tree` |
| `score` | counts the points of a finished game | `analysis`, `rules`, `tree`, `board` |
| `puzzle` | plays one puzzle: answers from the lines in its file, and tells right moves from wrong ones | `sgf`, `tree` |
| `books` | the sets of puzzles in their folder: finds, adds, and opens them | `io`, `puzzle`, `sgf`, `dialog` |
| `study` | which puzzles were solved or missed, when they are due again, and what to practice | `books`, `io`, `dialog` |
| `maker` | makes puzzles from the mistakes in a review | `review`, `books`, `puzzle`, `study`, `sgf`, `tree` |
| `author` | makes a puzzle from a position and the variations after it | `puzzle`, `setup`, `sgf`, `tree` |
| `layout` | decides where each move goes when the tree is drawn | `tree` |
| `edit` | the text of a comment being typed: cursor, selection, and lines | |
| `art` | paints the wood, stones, and shadows once, and draws them | `board` |
| `font` | the fonts, and adding the Chinese, Japanese, and Korean characters a game needs | `tree` |
| `sound` | makes the sound of a stone and plays it | |
| `render` | draws the board, stones, marks, analysis, and status line | `art`, `font`, `ui`, `grid`, `board`, `tree`, `setup`, `sgf`, `analysis`, `score` |
| `dialog` | the system's window for choosing a file, written once per system | `process` |
| `settings` | what moku remembers between runs, and new games | `io`, `play`, `review`, `study`, `rules`, `sgf`, `tree` |
| `files` | opens and saves the game on screen, and asks before changes are lost | `dialog`, `settings`, `sgf`, `tree` |
| `ui` | colors, text, and other drawing the panel and menu share | `art`, `font`, `edit`, `board`, `grid` |
| `report` | draws the review tab | `ui`, `font`, `render`, `review`, `maker`, `books`, `tree` |
| `match` | draws the play tab | `ui`, `play`, `sgf`, `tree` |
| `shelf` | draws the puzzles tab | `ui`, `font`, `render`, `edit`, `books`, `maker`, `puzzle`, `study`, `sgf` |
| `panel` | draws the panel beside the board and handles what is done in it | `match`, `report`, `shelf`, `author`, `ui`, `font`, `render`, `rules`, `layout`, `edit`, `analysis`, `score`, `settings`, `sgf`, `tree`, `board` |
| `menu` | draws the bar at the top, the question about saving, and the windows for settings and game info | `ui`, `font`, `files`, `settings`, `rules`, `sgf`, `dialog` |
| `main` | reads input, changes the tree, and draws each frame | all of them |

## The game tree

A node is one move and the full board after it. Nodes link to their parent, first child, and next sibling, so the first child is always the main line and its siblings are the variations. Storing the board in every node costs about 500 bytes each, but moving around the game is only a pointer change.

Nodes come from the tree's arena. Nothing in a game is freed on its own, so closing a game frees a few blocks instead of walking the tree.

## Undo

Every change to a game is a few steps that can each be done and taken back: a node goes in or out of its parent's children, a property gets other values, or a position is swapped for another. The tree keeps a list of them. Moving a variation, for example, is taking it out and putting it back somewhere else.

Since the arena never frees a single node, a deleted variation stays in memory until the game is closed, and undo only has to link it back in. Comments and game info are changed directly, and undo passes them by.

The tree's `version` goes up with every change to its nodes, which is how the panel knows to lay out the tree again and KataGo is asked again when a position was edited.

## SGF files

The reader is a recursive descent parser with one function per grammar rule. A node keeps every property from the file as plain text, including the ones moku has no use for, so saving a game loses nothing.

Files are read leniently, since real ones break the rules. The moves in a file are played even if they break the ko rule, and are only refused when they are off the board or suicide. A node that adds or removes stones and also has a move becomes two nodes, so every node is one or the other.

What KataGo thinks of a position goes in the `MOKU` property of its node, and becomes an analysis again when the file is read. It starts with a version and a check, which is a hash of everything KataGo was told: the stones, whose turn it is, captures, rules, and komi. When the check doesn't match, someone changed the game since, and the numbers are left out. Damaged ones are too, while a version moku doesn't know stays in the file as it is. Everything comes back exactly, except for the owner of each point, which is rounded to a single character.

## Opening and saving

`files` holds one action that waits, such as closing, until the question about unsaved changes is answered and any file is chosen. It never touches the game on screen itself. It hands a new tree to `main`, which is the only place where the old one is freed, after KataGo and the panel have let go of it.

On a Mac, the file window is the system's own and holds up everything else until it closes, which is why it is only opened between frames. On Linux another program shows it, and moku keeps running.

Games and settings are both written to a new file that then replaces the old one, so a crash never leaves half a file.

## KataGo

KataGo runs as a separate program, with a pipe into it and a pipe out of it. Both pipes are set to never wait, and `main` checks them once per frame, so a slow or stuck KataGo can't freeze the window and no threads are needed.

KataGo reads its input only after its network has loaded, so moku asks for its version first and counts it as ready when the answer arrives. It quits when its input closes, which happens even if moku crashes, though not before it has finished loading. When moku closes normally, it kills a KataGo that hasn't quit within a second.

## Analysis

Each question gets a new number, and an answer only counts if it has the number of the latest question. That is what keeps a late answer from landing on the wrong position. Moving to another position tells KataGo to stop working on the old one, and the next question waits a tenth of a second, so holding an arrow key asks once at the end.

An answer is checked completely before any of it is used, then stored in the node, from the tree's arena. Coming back to a position shows it again right away, and closing a game frees it with everything else.

A question holds the stones that were set up and the moves since, not just the position, since KataGo needs the moves for ko. Captures from before the setup are added to the komi when the rules count them. KataGo reports everything from Black's side, and `analysis` turns the suggestions around when White is to move.

## Playing

A game has its own last position, apart from the one on screen, so looking at earlier moves doesn't disturb it. KataGo only moves when both are the same and it is its turn.

To play at a rank, KataGo's second network says how likely a player of that rank is to choose each point, and one is picked at random with those odds. Whether to pass comes from the strong network, since people often pass too early or too late. At full strength, it plays the strong network's favorite move.

A bad move is found the same way as in a review, by comparing the lead before and after it. That is why KataGo thinks about both positions before it answers. The move gets the `BM` property, the usual mark for a bad move in SGF, and a review also looks for that mark next to the line it is about. This way, moves that were taken back still show up after the game was saved and opened again.

## Puzzles

A puzzle has a tree of its own, apart from the game's, so nothing done there can change the game. Its moves are the ones in the file. A move leads to the solution when a position that is marked as solved comes after it, and every such move counts as right. Other moves are added to the tree when they are played, where nothing marked can follow, so they need no rule of their own. The other side takes the first answer that still leads to the solution, or after a wrong move the first one there is.

A set is one file with many games. Only the open set is kept in memory, as text with the place where each puzzle begins, and a puzzle is parsed when it is shown. Adding a set copies the puzzles that can be read, so one broken file in a folder doesn't matter.

Progress is kept by what a puzzle is instead of where it is: its key is made from the stones and who plays first, so it stays the same when a set is renamed or gets more puzzles. That is why all sets are read once when the tab is first opened. Practice turns the text of a puzzle before it is parsed, so everything after that works on a normal puzzle, and progress always uses the key of the puzzle as it is in the file. Whether to practice a set is kept in the same list, under a key made from its name.

Making a puzzle from a mistake needs numbers that can be compared. In the search from before the move, most moves only got a small part of the visits, and their numbers can be off by more than what separates right from wrong. So every move that looked good gets a search of its own, and they are compared by what those say. These moves aren't part of the game, so they go in a tree that `maker` has for itself, and KataGo is asked about that one until it is done. A move that isn't right, but too good to count as wrong, has the property `MOKUCLOSE` in the file.

## Reviewing

A review is only an order in which to ask KataGo about positions: first each one on the line that doesn't have enough visits yet, and then those around the biggest mistakes again. The answers go in the tree like all others, so a review can stop and continue at any time, and the graph and the list are found again from the tree every frame. When it finishes, the last position gets the `MOKUEND` property, so a saved review is about the same line after the game is opened again.

A move loses the difference between Black's lead before it and after it, or nothing if it was KataGo's first choice. Both numbers come from separate searches and are a bit off, so among hundreds of moves some always look like mistakes by chance. That is what the second step is for. It can turn up new ones as well, so there is a limit on how many positions it takes.

## Counting

A group is dead when KataGo gives its points to the opponent, taken over the whole group, so its stones never disagree. With the dead stones gone, every empty area that touches one color belongs to it. An area that touches both is nobody's in a final count. In an estimate, KataGo's opinion decides each of its points.

The count is redone every frame, so it follows KataGo as it thinks longer. The first correction by the player ends that. It belongs to one position and stops by itself when anything else is on screen.

[cJSON](https://github.com/DaveGamble/cJSON) reads the answers. It is in `third_party`, version 1.7.19, unchanged.

## The panel

The panel is drawn from scratch every frame, and each part handles its own mouse and keys while it is drawn. [raygui](https://github.com/raysan5/raygui) does the checkboxes and scrollbars. It is in `third_party`, version 5.0, unchanged. It has no text box with more than one line, so the comment uses `edit`.

In the tree, a move and its first children share a row, and every other variation gets the highest row below with room for it. That is only worked out again when a move is added, and only the part in view is drawn, so files with tens of thousands of variations stay quick.

A comment goes back into the tree when typing stops, and before the game is saved.

## Superko

The board only knows simple ko, since it can't see earlier positions. The tree compares the hash of each new position with every position back to the root.

## Cells

A board has a ring of border cells around it, so checking a neighbor never needs a bounds check. The cell for a column and row is `(row + 1) * stride + col + 1`, where `stride` is the board size plus 2.
