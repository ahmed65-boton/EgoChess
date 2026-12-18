MASTER_IMPLEMENTATION_NOTES.md --- EgoChess Steps 1–12 Handoff
==============================================================
Status: Steps 1–12 delivered as sequential ZIPs; current tree = Step 12
Latest deliverable: EgoChess_Step12.zip
Next: Step 13 final verification (then Step 14 single PS1 rebuild script)

This is the consolidated Claude→ChatGPT handoff before Step 13 / PS1.
Inspect actual files in EgoChess_Step12.zip before claiming behavior.

1. Project snapshot
-------------------
Stack: C++20, CMake 3.25+, vcpkg (sdl3, nlohmann-json, catch2), Stockfish as separate UCI exe.
Layout (Step 12):
  app/           App.cpp/h main.cpp — UI loop, modes, panels
  core/          board, moves, clocks, rating
  engine/        UCIEngine, Opponent
  commentary/    offline move classification + response DB consumer
  pgn/           PGN parse/export, Analyzer background thread
  storage/       recent (5) + 30 manual slots, atomic JSON
  settings/      persistent settings.json
  platform/      SDL3 window/render + procedural audio
  installer/     custom Windows installer/uninstaller
  licenses/      Stockfish GPLv3 notice + packaging licenses
  data/          good_responses.json, bad_responses.json (~50k each)
  scripts/       generate_responses.py
  tests/         Catch2: core, engine, commentary, rating, opponent, pgn, storage, settings, installer assets

Build (Windows PowerShell 7):
  $env:VCPKG_ROOT = "C:\vcpkg"
  cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
  cmake --build build --config Debug
  cmake --build build --config Debug --target stage_payload
  ctest --test-dir build -C Debug --output-on-failure
  # optional: copy official stockfish.exe into build/Debug/payload/
  .\build\Debug\EgoChess.exe
  .\build\Debug\EgoChessInstaller.exe
  .\build\Debug\EgoChessInstaller.exe /verify

2. Stage map (what was built)
-----------------------------
1 Foundation — CMake/vcpkg, SDL3 window/event loop, core/platform/app split, Catch2 smoke
2 Chess core — board, legal gen, FEN, specials, check/end, repetition/50-move, perft hooks
3 Board/gameplay — render, mouse, highlights, history, pass-and-play, end screens
4 Clocks — six Fischer controls, flag fall, tests
5 Stockfish — UCI process, worker, MultiPV/eval, recovery
6 Commentary — classification, events, 100k response DB + generator/validator
7 Rating/UI tiers — 3000 start, degradation tiers (premium→cardboard pixel)
8 Computer opponents — Elo limit strength, resign/draw heuristics, calibration
9 PGN/analysis — parser/exporter, multi-game, background Analyzer, eval graph, labels
10 Storage/history — recent 5 human games, 5 slots × 6 TC, atomic write, confirm overwrite
11 Settings/polish — settings.json, SFX, move anim, settings panel, new game
12 Installer — custom C++ install/uninstall, shortcuts, manifest, GPLv3 packaging

3. Shortcuts taken (global)
---------------------------
Area | Shortcut | Trade-off
UI text | Rect-only panels (no SDL_ttf labels in app) | Usable but unlabeled controls
Analysis engine | Second Stockfish process | No shared-engine priority vs live game
Installer GPLv3.txt | Short packaging reference + URL | Public redistrib needs full FSF text
stockfish.exe | Not embedded; drop into payload | Manual packaging step
Draw offers | Auto-accept in opponent path | No dialog
SAN export | No +/# check markers | Cosmetic
Animation | Board updated immediately; visual lerp only | Simple but not pre-move state
Audio | Procedural beeps | No sample assets
Recent storage | Single recent.json rewrite | Fine for N=5
Platform tests | No Windows execution in build environment | All Win paths untested live

4. Explicitly not done yet (Steps 13–14)
----------------------------------------
- Step 13: clean Windows build verification, full test/perft pass, live Stockfish, installer run
- Step 14: single self-contained PowerShell rebuild script embedding all final sources
- Hardening: shared engine queue, TTF text, full GPLv3 file, code signing
- File picker for PGN import; analysis move-list navigation

5. Known risks / must-verify on Windows
---------------------------------------
Must fix / verify
1. Full compile + ctest on MSVC or MinGW with vcpkg triplets
2. UCIEngine process pipes + Analyzer bestmove wait (stale bestmove risk)
3. SDL3 audio API (SDL_OpenAudioDeviceStream) on target SDL3 version
4. Installer wmain linkage (MSVC /ENTRY vs MinGW -municode)
5. SHGetKnownFolderPath + shortcut/registry on real user profile
6. Perft values vs known reference (core correctness)
7. Response JSON load performance/memory at startup
8. Replace licenses/GPLv3.txt with full text before public Stockfish redistrib

Should improve
1. SDL_ttf (or similar) for real labels
2. Single engine with priority: live game > analysis
3. Explicit GameResult enum instead of end_msg_ string heuristics
4. Clear bestmove between Analyzer searches
5. rating_at_start_ reset already on new game — confirm all paths

Optional
1. PGN file dialog / drag-drop
2. Eval graph click-to-ply
3. Hash check for stockfish.exe in installer /verify

6. Verification status
----------------------
Checks actually run in this environment: none on Windows.
No claim that EgoChess.exe, tests, Stockfish, or installer succeeded on target.
Static review only for later stages; early stage reports similarly constrained.

7. Files of record
------------------
Authoritative tree: contents of EgoChess_Step12.zip
Prior stage ZIPs (EgoChess_Step1.zip … Step11.zip) are historical snapshots.
Data: data/good_responses.json, data/bad_responses.json (large; generated deterministically).

8. Reviewer instructions
------------------------
- Read the ZIP, not this note alone.
- Prioritize: legality of moves, UCI correctness, storage overwrite protection, installer not deleting user saves, GPLv3 separation of Stockfish.
- Do not rewrite working code for style.
- Do not implement Step 14 PS1 until Step 13 verification is approved.
- Prefer minimal patches over architecture churn.

9. Suggested Step 13 checklist (for next agent/user)
----------------------------------------------------
[ ] Clean configure + build Debug (and optionally Release)
[ ] ctest all green
[ ] perft depth 3–4 on startpos matches known counts
[ ] Play vs Stockfish one game; resign/draw paths
[ ] Commentary loads DB; sample GOOD/BAD text appears
[ ] Import sample PGN; run analysis; graph updates
[ ] Save/load manual slot; recent excludes bot games
[ ] Settings survive restart
[ ] stage_payload + installer /verify; uninstall leaves %LocalAppData%\EgoChess saves
[ ] Record any failures in STAGE_REPORT for Step 13

