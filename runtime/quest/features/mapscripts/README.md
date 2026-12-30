# features/mapscripts: a map's own scripts as checked data

A content pack may bring `scripts/<16 hex>.ecsp` (listed in `pack.json` like every file). That is no library: it is a list of the
steps of the script, in the format EchoConstruct writes. What it may do is written in `docs/MAP-SCRIPTS.md`.

1. While the packs are put in use, `Check` reads every program with the checker (Rust, `third_party/echoconstruct/loader/script-check`).
   One that breaks a rule: the whole pack is left off, and the log says why.
2. The game asks for the script as for any other (`features/scripts` has its `dlopen`). `Open` reads and checks the program again, the
   bytes that are used, hands it to the host (`third_party/echoconstruct/loader/script-host`) and gives the game this runtime as
   the script's library.
3. The game looks up `setup_bindings` there. The host sees in the game's record which script is meant and fills in its functions.

No code is made while the game runs, and there is no way back to a library when a program is refused.

**Tried on a Quest 3 with the build before the last rebases; the rebased build itself was not.** To look at first: that the game's record holds the same handle as `OwnLibrary` gives, and that
closing a script leaves the runtime loaded.
