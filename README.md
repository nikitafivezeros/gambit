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