# EvrMapLoader.dll

The map loader `src/maps/maps_pc.cpp` starts (host ABI 2, `src/maps/evr_map_loader_abi.h`), prebuilt. Its source is in
EchoConstruct (`loader/plugin`, target `EvrMapLoader`, MSVC); its licence is MIT. `release.yml` copies it beside
`evr-runtime.dll`.

| | |
| --- | --- |
| Version | 1.0.0 (`EvrMapLoaderVersion`, in the log line "EvrMapLoader 1.0.0 starting") |
| Source | EchoConstruct release 1.0.0, folder `loader/` |
| Map API | 3 (`MapLoaderApi` in the file's version resource) |
| SHA-256 | `a99c3b1b4367fd5d8b2c5536e4c816af6a24f3997ee1c09654e23bd12ec53b01` |

Several maps can be installed together, also when they add the same names with different contents.
Maps with long names load in Oculus' own game folder too: the unpacked files have shorter paths.

What it does with a map's scripts: `docs/MAP-SCRIPTS.md`.
