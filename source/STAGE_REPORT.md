# Step 13 revision and checks

Based on the complete EgoChess_Step13.zip in the supplied archive. The earlier master note references Step 12. Original notes and the original report are preserved under docs. Use README.md for current build instructions.

## Changes

- Labeled, resizable SDL3 interface with cached SDL3_ttf text, chess symbols, color tiers, coordinates, check and last-move highlights, clocks, commentary and SAN history. The lowest tier uses letter pieces to keep all controls accessible.
- Explicit results for saves and exports, draw prompt, player resignation, promotion choices and confirmation before replacing or deleting games.
- File dialog, drop support, PGN export, sample games, move navigation, clickable graph, keyboard replay and a separate review board.
- Single Stockfish process with exclusive live/review use, cancellation and joined worker shutdown, bounded wait, bestmove reset, primary PV filtering and local fallback. The live board pauses during review. There is no simultaneous background analysis of a different game during live play.
- Corrected engine target include paths and Analyzer callback signature, SAN letters and check suffixes, multi-game headers, FEN bounds, en passant repetition, clock handling and obsolete test expectations.
- Static Windows build helper, mandatory response files, full GPLv3 text, optional engine checksum and restricted uninstall manifest handling. No code signing or embedded-source Step 14 script. The handoff reserves that script for approval after Windows verification.

## Checks run in Linux

- Compiled the C++20 core, rating, engine (non-Windows paths) and PGN/analysis sources with g++. Executed 41 portable test cases using a temporary assertion runner implementing the test macros. All passed. This was not the full Catch2/CTest run.
- Perft passed at starting depths 1–4 (20, 400, 8,902, 197,281), Kiwipete and reference positions 3 and 4 through depth 3.
- Headless smoke passed using the real App game loop with stubbed platform, storage, commentary and settings. Played Fool's Mate, reviewed it, navigated by keyboard and graph, returned to the live result and switched between the two sample games.
- Python validator checked 50,000 good and 50,000 bad entries for schema, count and uniqueness within each set.

## Still to verify on Windows

- Run Setup.cmd on a clean Windows x64 machine. The full link, real SDL rendering, font coverage, audio, Catch2 suite including JSON storage/settings/commentary, and PowerShell helper were not executed in Linux.
- Test Stockfish play, start and cancel analysis, draw/resignation and timeout recovery. Check review markers using Sample.pgn.
- Save, cancel an overwrite, restart, verify prior game and settings. Install with the staged payload, run /verify, uninstall and confirm saves remain.
