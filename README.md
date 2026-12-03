# Gambit

![Gambit checking an Italian Game position](screenshot.png)

A minimal chess board for checking positions from a book. One window, one
job: place pieces, play both sides freely, and round-trip the position
through FEN. No rules are enforced — the book is the rulebook.

Follows the Omarchy theme live (colors, accent, light/dark mode, window
rounding) and the Omarchy language — catalogs ship for en, ru, de, es, fr, uk.

The window opens tiled like any other app and scales to any size — the board
is always a square of the smaller side, so fullscreen and wide tiles keep the
controls on screen. `Super+T` floats/tiles it; `S` pops it into a compact
560×720 floating window.

## Use

- **Move**: drag a piece to its target, or click it and then click the target
  square. In play mode grabbing a piece dots its legal targets. Any move is
  legal in the editor, captures included; the side to move switches
  automatically.
- **Place**: pick a piece in the palette, then click squares to stamp it.
  `Esc` or a second click on the palette button leaves placement mode.
- **Remove**: right-click a square, or stamp with the `✕` eraser.
- **FEN or move**: the field under the board always shows the current
  position. Paste a FEN and press `Enter` to load it, or type a move in SAN
  (`e4`, `Nf3`, `exd5`, `O-O`, `e8=Q`) and press `Enter` to play it. Illegal
  or ambiguous moves are reported in the window. The `⧉` button copies the
  FEN; `Ctrl+Shift+C` copies the whole move line.
- **Move line**: the played line appears under the board in SAN. Click any
  move (or use `←`/`→`) to step through it; the line stays whole while you
  browse, and playing from an earlier point branches it.
- **Captured pieces**: lost pieces of each side are shown under the board
  with the material difference.
- **Analysis**: in the editor, `A` toggles a Stockfish analysis of the current
  position — the evaluation (white's perspective) appears in the bottom row
  and a translucent arrow marks the best move. The arrow lives until the next
  move or until analysis is switched off. During play the evaluation updates
  continuously without the arrow.

## Book pane (epub / fb2)

`B` opens a book pane beside the board (the window widens); **Open book**
picks an `.epub`, `.fb2`, `.fb2.zip` or `.xhtml` file. Epubs are extracted with
`bsdtar` and read chapter by chapter (`‹` / `›`); fb2 is parsed from XML.
Every diagram of the chapter appears as a clickable thumbnail under the text:
clicking it recognizes the position (built-in shape matcher, no network, no
LLM needed) and puts it on the board, inferring castling rights from king and
rook placement. Diagrams are assumed white-at-bottom — the common book style;
a black-side diagram loads mirrored, flip it with `F` afterwards if needed.
Recognition failures are reported in the window with the offending square.

## Library, files and sessions

- `L` opens the library panel: named positions with their move lines, stored
  in `~/.local/share/gambit/library.json`. `Ctrl+S` saves the current position
  under a name (chapter, variation); click an entry to load it, `✕` deletes it.
- `Ctrl+O` / `Ctrl+E` import / export PGN through the desktop file portal.
  Import replays the moves with full legality checks; a setup FEN header is
  honoured.
- The session (position, line, mode, level, side) is saved automatically and
  restored on launch, so a book study survives restarts.
- Headless commands, no display needed:

  ```sh
  gambit fen check "<fen>"        # validate, exit 0/1
  gambit pgn export out.pgn       # from the saved session
  gambit pgn import in.pgn        # becomes the saved session
  gambit library list             # names + FENs
  gambit library export out.json  # one-file backup (e.g. into an Obsidian vault)
  ```

## Rules and safety nets

- Play mode ends games by checkmate, stalemate, insufficient material,
  threefold repetition and the 50-move rule.
- FEN loaded in play mode is validated: exactly one king per side, no pawns
  on rank 1/8, and the side not to move may not be in check.
- If Stockfish crashes, a `⟳` button appears in the bottom row to restart it.

## Play against Stockfish

`P` (or the **Play** button) switches from the free editor to a game against
Stockfish with full rules: legal moves only, castling, en passant, promotion
(with a Q/R/B/N choice), check, checkmate, stalemate and insufficient-material
draws. Five levels (`1`–`5`, or click the level button) map to Stockfish skill
0/3/7/13/20 at depth 2/4/8/12/18. The engine pauses two seconds before
answering so replies do not feel instant. A second Stockfish instance keeps a
live evaluation of the position (white's perspective, `+0.7`, `-M3`) in the
play row. **You: White/Black** swaps sides and starts a new game; **New game**
(`N`) restarts. Undo takes back a whole round (your move + the engine's
reply). Loading a FEN in play mode starts a game from that position. Without
Stockfish installed the app says so in the window and stays in the editor
(`sudo pacman -S stockfish` is not an option on Arch — the binary lives in
`~/.local/bin/stockfish`).

## Shortcuts

| Key | Action |
| --- | --- |
| `?` | Shortcut overlay |
| `Q` | Quit |
| `F` | Flip board |
| `R` | Reset to the starting position |
| `C` | Clear board |
| `T` | Switch side to move |
| `S` | Compact floating window (560×720, centered) |
| `P` | Play / edit mode |
| `A` | Toggle analysis (edit mode) |
| `N` | New game (play mode) |
| `1`–`5` | Engine level (play mode) |
| `Ctrl+O` | Import PGN |
| `Ctrl+E` | Export PGN |
| `B` | Book pane (epub / fb2) |
| `L` | Library panel |
| `Ctrl+S` | Save position to library |
| `←` / `→` | Step back / forward through the move line |
| `Ctrl+Shift+C` | Copy the move line (SAN) |
| `Q`/`R`/`B`/`N` | Promotion choice (while offered) |
| `Esc` | Cancel selection / placement |
| `Ctrl+Z` | Undo |
| `Ctrl+Shift+Z` | Redo |

Shortcuts are suspended while the FEN field has focus, so typing a FEN never
triggers them.

## Build and install

```sh
bin/build     # qmake6 + make into build/gambit
bin/test      # Qt Test suite, offscreen
bin/install   # makepkg -fsi: binary, icon and launcher entry
```

Needs `qt6-base`, `qt6-declarative`, `qt6-wayland` — all part of Omarchy.

## License

MIT, see [LICENSE](LICENSE). The Theme watcher and Translator follow Omacut
and Monologue (MIT, David Heinemeier Hansson).