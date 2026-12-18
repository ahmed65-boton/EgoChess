EgoChess --- Stage 13 Report (Final Verification)

Implemented / verified in this stage
- Fixed Board::set_fen Piece/PieceType assignment bug (would not compile as C++20 strictly).
- Standalone perft smoke (Linux g++): startpos d1–d4, kiwipete d1–d3, position3 d1–d3, position4 d1–d3 — ALL MATCH known counts.
- Standalone PGN parse/export smoke: 4-move game OK.
- Added tests/test_perft.cpp (Catch2) with the same reference positions.
- UCIEngine::clear_info() + Analyzer clears before each go (stale bestmove fix).
- scripts/verify_step13.ps1 for Windows automated configure/build/ctest/stage_payload.
- core_version bumped to 0.13.0-step13.

Windows / full product verification (MUST be run on target)
These were NOT executed here (Linux agent, no Windows SDL3/vcpkg/Stockfish):
- cmake + MSVC/MinGW build of EgoChess / tests / installer
- ctest suite on Windows
- Live Stockfish UCI game
- Commentary DB load in app
- Storage paths under LocalAppData
- Installer install/verify/uninstall
- Settings audio/anim UI
- Background analysis with real engine

Exact Windows PowerShell 7 commands
1. $env:VCPKG_ROOT = "C:\vcpkg"
2. cd <EgoChess>
3. pwsh -File scripts\verify_step13.ps1
   # or manually:
4. cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
5. cmake --build build --config Debug
6. ctest --test-dir build -C Debug --output-on-failure
7. cmake --build build --config Debug --target stage_payload
8. Copy official stockfish.exe next to EgoChess.exe and into payload/
9. .\build\Debug\EgoChess.exe
10. .\build\Debug\EgoChessInstaller.exe ; .\build\Debug\EgoChessInstaller.exe /verify

Checks actually run here
- g++ -std=c++20 perft suite: PASS (start d1–4, kiwi d1–3, pos3 d1–3, pos4 d1–3)
- g++ PGN parse/export smoke: PASS
- Static review of installer/storage/settings paths

Known limitations
- Full Windows binary verification deferred to user machine.
- Catch2/SDL/nlohmann not available in agent environment for full test binary link.
- GPLv3.txt still short packaging form.

Files created/modified
- core/core.cpp (set_fen fix, version)
- engine/UCIEngine.h/cpp (clear_info)
- pgn/Analysis.cpp (clear before search)
- tests/test_perft.cpp (new)
- scripts/verify_step13.ps1 (new)
- CMakeLists.txt (test_perft)
- STAGE_REPORT.md

Next stage scope (Step 14, on approval)
- Final rebuild script: one self-contained PowerShell script embedding every final project file...

STOP: waiting for approval before starting Step 14.
