# EgoChess for Windows x64

Start with this guide. The files in docs are historical handoff notes. This package contains the complete revised Step 13 source tree. You do not need to merge any previous ZIPs.

## First run

1. Install [Visual Studio 2022 Build Tools](https://aka.ms/vs/17/release/vs_BuildTools.exe). Select **Desktop development with C++**, MSVC v143 x64/x86, a Windows SDK and C++ CMake tools (CMake 3.25 or later). Install [Git for Windows](https://git-scm.com/download/win). Restart your terminal after installing.
2. Extract the ZIP to a short writable path such as D:\Games. Open the extracted EgoChess directory containing Setup.cmd and CMakeLists.txt.
3. Optional for computer games and evaluation — download a compatible Windows x64 build from [Stockfish](https://stockfishchess.org/download/). Extract it, copy the engine executable next to Setup.cmd and rename the copy stockfish.exe. Enable file extensions in Explorer to avoid stockfish.exe.exe. The engine is separate and is not bundled.
4. Double-click **Setup.cmd**. The first build requires internet for vcpkg and dependencies. It uses VCPKG_ROOT if set, then C:\vcpkg if present, otherwise a new checkout under %LOCALAPPDATA%\EgoChessBuild. It checks for the compiler, builds Release, runs CTest, stages the package, and starts the game. It uses a process-only PowerShell policy setting. It does not change machine policy or install the game into Windows.
5. Next time, open **build-static\Release\EgoChess.exe**. Keep the adjacent data and licenses directories. If adding Stockfish later, put stockfish.exe beside this executable and select Settings, Stockfish and Start new game. Rerun setup with the engine in the project root to include it in the installer payload.

## How to play

- Click a piece, then its destination. Click another friendly piece to switch selection. Choose a knight, bishop, rook or queen on promotion. White plays the first move without clock pressure.
- Settings controls the next game's opponent and time control. Click the setting to cycle choices. Sound, volume, legal hints and animations update immediately. Starting a new game replaces the current board, so save it first if needed.
- Without Stockfish the game allows two people to play on this computer. The engine plays Black when enabled. Engine draw offers can be accepted or declined. The displayed rating is local to the session and tracks White. Live commentary uses simple board heuristics. Engine scores are shown separately in review.
- Saves offers five slots per time control. Select a tab, then Save. Select an occupied slot to replay it. Stored games open in review and cannot resume with their old clocks. Completed local games appear in Recent. Bot games and imported PGNs do not occupy recent slots.
- Use Review game, Open PGN, or drop **Sample.pgn** onto the board. Select Prev or Next to switch games. Use Left, Right, Home, End, move buttons or the graph to jump to a position. Export PGN writes the selected game. The reader supports main lines, skips variations and limits file size to 4 MB. Unsupported games can be skipped. Preserve original annotated files.
- Review pauses the live board and clock. It borrows the single engine for depth-10 analysis. Esc or Return to board stops review and restores the current game. Wait for Black to finish before opening a review. Settings and Saves leave a running clock active.
- Settings and game records are stored separately under %LOCALAPPDATA%\EgoChess.

## Command line and optional installation

From the extracted project folder, use Windows PowerShell or PowerShell 7.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\verify_step13.ps1 -Launch
~~~

Build and test a Debug configuration with a specific engine using the following command.

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\verify_step13.ps1 -Config Debug -Stockfish "D:\Engines\stockfish.exe" -Launch
~~~

To install for the current Windows user after building, close the game and run the following commands.

~~~powershell
.\build-static\Release\EgoChessInstaller.exe
.\build-static\Release\EgoChessInstaller.exe /verify
~~~

Keep the payload folder next to the installer. The installer targets %LOCALAPPDATA%\Programs\EgoChess. The verification command checks installed files and compares the installed engine to its installation-time SHA-256 if packaged. This is a change check, not publisher authentication. Use Windows Installed apps to uninstall. The uninstaller itself may remain while locked. Save files are outside the install folder.

## Troubleshooting

- If setup stops, read the first error. Check that the Visual Studio 2022 C++ workload is installed and that Git can reach GitHub. Set VCPKG_ROOT to a working vcpkg checkout or unset a stale value. Run Setup.cmd again after the correction.
- If Stockfish is unavailable, run the engine directly from a terminal. A compatible UCI executable should respond to the command uci with uciok. Enter quit to exit. Check the file name and choose a compatible CPU build.
- The supported build uses x64-windows-static. Ignore the old dynamic build instructions in docs. Setup uses the installed Windows Segoe UI and Segoe UI Symbol fonts.
- For distribution, review third-party license and source obligations. No signing keys or Stockfish binaries are provided.
