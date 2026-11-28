---
layers: [qol]
bump: minor
games: [armada2]
status: Installed, not yet seen in game
---

### Added
- QOL-12: holding Shift speeds up the held scroll (the scroll keys, WASD or arrows, and the screen's edge) by `ShiftScroll=` (default 2; 1 is off, stock), and the scroll keys work with Shift held: each `scroll_*` chord's Shift-up key is dropped in the parsed key map, `Input.map` untouched (hook `qol.scroll_boost`, `mCheckCameraPan`'s `fild [SCROLL_ACCELERATION]`). Only this player's camera changes.
