EgoChess custom installer
=========================

Build
- Target: EgoChessInstaller (see CMakeLists.txt)
- Windows only for full functionality

Usage
- EgoChessInstaller.exe              Install to %LocalAppData%\Programs\EgoChess
- EgoChessInstaller.exe /nodesktop   Install without desktop shortcut
- EgoChessInstaller.exe /uninstall   Uninstall (also via Uninstall.exe)
- EgoChessInstaller.exe /verify      Verify required files + GPLv3 notice

Payload layout (beside installer or in payload/)
- EgoChess.exe
- stockfish.exe (optional but recommended)
- data/good_responses.json
- data/bad_responses.json
- licenses/STOCKFISH_GPLv3_NOTICE.txt
- licenses/GPLv3.txt
- licenses/EGOCHESS_LICENSE.txt

Stockfish GPLv3
- Stockfish is shipped as a separate executable only (UCI child process).
- NOTICE and GPLv3 text are always installed when present in payload.
- Obtain stockfish.exe from official releases when packaging a public build.
- Source: https://github.com/official-stockfish/Stockfish

Uninstall leaves user data under %LocalAppData%\EgoChess (settings/saves) intact.
