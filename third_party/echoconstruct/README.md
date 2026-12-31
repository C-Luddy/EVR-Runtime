# EchoConstruct: script checker and script host

An unchanged copy from EchoConstruct release 1.0.0 (link: `runtime/maploader/README.md`), MIT licence (`LICENSE`). It checks and runs a
map's own scripts, which come as data (`docs/MAP-SCRIPTS.md`). Used by the Quest runtime only (`runtime/quest/features/mapscripts`).

- `loader/script-check`: Rust, no dependencies. Built into `libevr_http_quest.a`.
- `loader/script-host`: C++20, no dependencies beyond the NDK.
- `data`: which of the game's steps a script may use. Read while the checker is built.

Don't change it here: change it there and copy the same files again.
