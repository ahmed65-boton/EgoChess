# EgoChess

A lightweight native Windows chess application with SDL3, custom browser-style window chrome, original SVG chess pieces, local games, PGN review and UCI engine integration.

The editable application source is in `source/`. The piece artwork is under `source/assets/pieces/`; PNG textures derived from it are embedded in the C++ source for fast native rendering.

## Build
Use Visual Studio 2022 Build Tools, the Windows SDK and CMake 3.25+. Supply local precompiled SDL3/SDL3_ttf paths via the CMake EGO_SDL3_* and EGO_TTF_* variables. The existing installed project's CMake cache already contains these paths. Stockfish is a separate UCI engine and is not bundled in this Git repository. Local profiles, game saves, builds, SDKs and binaries are intentionally excluded.
