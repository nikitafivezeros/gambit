# Gambit

![Gambit checking an Italian Game position](screenshot.png)

A minimal chess board for checking positions from a book. One window, one
job: place pieces, play both sides freely, and round-trip the position
through FEN. No rules are enforced — the book is the rulebook.

Follows the Omarchy theme live (colors, accent, light/dark mode, window
rounding) and the Omarchy language (English and Russian catalogs ship in the
binary).

The window opens tiled like any other app and scales to any size — the board
is always a square of the smaller side, so fullscreen and wide tiles keep the
controls on screen. `Super+T` floats/tiles it; `S` pops it into a compact
560×720 floating window.

## Use

- **Move**: click a piece, then click the target square. Any move is legal,
  captures included; the side to move switches automatically.
- **Place**: pick a piece in the palette, then click squares to stamp it.
  `Esc` or a second click on the palette button leaves placement mode.
- **Remove**: right-click a square, or stamp with the `✕` eraser.
- **FEN**: the field under the board always shows the current position.
  Paste a FEN and press `Enter` to load it (placement and side to move are
  read; castling/en-passant/counters are normalised to `- - 0 1`). The `⧉`
  button copies the FEN to the clipboard.

## Play against Stockfish

`P` (or the **Play** button) switches from the free editor to a game against
Stockfish with full rules: legal moves only, castling, en passant, promotion
(auto-queen), check, checkmate, stalemate and insufficient-material draws.
Five levels (`1`–`5`, or click the level button) map to Stockfish skill
0/3/7/13/20 at depth 2/4/8/12/18. **You: White/Black** swaps sides and starts
a new game; **New game** (`N`) restarts. Undo takes back a whole round
(your move + the engine's reply). Loading a FEN in play mode starts a game
from that position. Without Stockfish installed the app says so in the
window and stays in the editor (`sudo pacman -S stockfish`).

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
| `N` | New game (play mode) |
| `1`–`5` | Engine level (play mode) |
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