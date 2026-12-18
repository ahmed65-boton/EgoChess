cmake_minimum_required(VERSION 3.25)
project(EgoChess CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(/utf-8)
endif()
add_compile_definitions(NOMINMAX)
add_library(SDL3::SDL3 SHARED IMPORTED)
set_target_properties(SDL3::SDL3 PROPERTIES
    IMPORTED_IMPLIB "${EGO_SDL3_LIB}"
    IMPORTED_LOCATION "${EGO_SDL3_DLL}"
    INTERFACE_INCLUDE_DIRECTORIES "${EGO_SDL3_INCLUDE}")
add_library(SDL3_ttf::SDL3_ttf SHARED IMPORTED)
set_target_properties(SDL3_ttf::SDL3_ttf PROPERTIES
    IMPORTED_IMPLIB "${EGO_TTF_LIB}"
    IMPORTED_LOCATION "${EGO_TTF_DLL}"
    INTERFACE_INCLUDE_DIRECTORIES "${EGO_TTF_INCLUDE}"
    INTERFACE_LINK_LIBRARIES SDL3::SDL3)
add_library(ego_json INTERFACE)
target_include_directories(ego_json INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
add_library(nlohmann_json::nlohmann_json ALIAS ego_json)

add_library(egochess_core STATIC
    core/core.cpp
    core/Rating.cpp
)
target_include_directories(egochess_core PUBLIC core)

add_library(egochess_engine STATIC
    engine/UCIEngine.cpp
    engine/Opponent.cpp
)
target_include_directories(egochess_engine PUBLIC engine core)
target_link_libraries(egochess_engine PUBLIC egochess_core)

add_library(egochess_commentary STATIC
    commentary/Commentary.cpp
)
target_include_directories(egochess_commentary PUBLIC commentary core)
target_link_libraries(egochess_commentary PUBLIC nlohmann_json::nlohmann_json egochess_core)

add_library(egochess_pgn STATIC
    pgn/PGN.cpp
    pgn/Analysis.cpp
)
target_include_directories(egochess_pgn PUBLIC pgn core engine)
target_link_libraries(egochess_pgn PUBLIC egochess_core egochess_engine)

add_library(egochess_storage STATIC
    storage/Storage.cpp
)
target_include_directories(egochess_storage PUBLIC storage core pgn)
target_link_libraries(egochess_storage PUBLIC nlohmann_json::nlohmann_json egochess_core egochess_pgn)

add_library(egochess_settings STATIC
    settings/Settings.cpp
)
target_include_directories(egochess_settings PUBLIC settings core)
target_link_libraries(egochess_settings PUBLIC nlohmann_json::nlohmann_json egochess_core)
if(WIN32)
  target_link_libraries(egochess_settings PUBLIC shell32 ole32)
  target_link_libraries(egochess_storage PUBLIC shell32 ole32)
endif()

add_executable(EgoChess WIN32
    app/main.cpp
    app/App.cpp
    platform/platform.cpp
    network/Online.cpp
)
target_include_directories(EgoChess PRIVATE app platform core engine commentary pgn storage settings network)
target_link_libraries(EgoChess PRIVATE egochess_core egochess_engine egochess_commentary egochess_pgn egochess_storage egochess_settings SDL3::SDL3 SDL3_ttf::SDL3_ttf)
if(WIN32)
  target_link_libraries(EgoChess PRIVATE comdlg32 ws2_32 windowscodecs ole32)
endif()

enable_testing()
option(EGO_BUILD_TESTS "Build Catch2 tests" ON)
if(EGO_BUILD_TESTS)
find_package(Catch2 3 CONFIG REQUIRED)
add_executable(egochess_tests
    tests/test_main.cpp
    tests/test_engine.cpp
    tests/test_commentary.cpp
    tests/test_rating.cpp
    tests/test_opponent.cpp
    tests/test_pgn.cpp
    tests/test_storage.cpp
    tests/test_settings.cpp
    tests/test_installer_assets.cpp
    tests/test_perft.cpp
)
target_include_directories(egochess_tests PRIVATE core engine commentary pgn storage settings)
target_link_libraries(egochess_tests PRIVATE egochess_core egochess_engine egochess_commentary egochess_pgn egochess_storage egochess_settings Catch2::Catch2WithMain)
include(CTest)
include(Catch)
catch_discover_tests(egochess_tests)
endif()

add_custom_command(TARGET EgoChess POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:EgoChess>/data
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/data/good_responses.json
        ${CMAKE_SOURCE_DIR}/data/bad_responses.json
        $<TARGET_FILE_DIR:EgoChess>/data
)

# Custom installer (Windows); stub on other platforms
add_executable(EgoChessInstaller installer/Installer.cpp)
if(WIN32)
  target_link_libraries(EgoChessInstaller PRIVATE shell32 ole32 uuid advapi32)
  if(MINGW)
    target_link_options(EgoChessInstaller PRIVATE -municode)
  endif()
  # wmain entry
  if(MSVC)
    set_target_properties(EgoChessInstaller PROPERTIES LINK_FLAGS "/ENTRY:wmainCRTStartup")
  endif()
endif()

# Copy licenses next to EgoChess for packaging
add_custom_command(TARGET EgoChess POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:EgoChess>/licenses
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/licenses/STOCKFISH_GPLv3_NOTICE.txt
        ${CMAKE_SOURCE_DIR}/licenses/GPLv3.txt
        ${CMAKE_SOURCE_DIR}/licenses/EGOCHESS_LICENSE.txt
        $<TARGET_FILE_DIR:EgoChess>/licenses
)

# Helper: stage payload folder beside installer
add_custom_target(stage_payload
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:EgoChessInstaller>/payload
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:EgoChessInstaller>/payload/data
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:EgoChessInstaller>/payload/licenses
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:EgoChess> $<TARGET_FILE_DIR:EgoChessInstaller>/payload/EgoChess.exe
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/data/good_responses.json
        ${CMAKE_SOURCE_DIR}/data/bad_responses.json
        $<TARGET_FILE_DIR:EgoChessInstaller>/payload/data
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/licenses/STOCKFISH_GPLv3_NOTICE.txt
        ${CMAKE_SOURCE_DIR}/licenses/GPLv3.txt
        ${CMAKE_SOURCE_DIR}/licenses/EGOCHESS_LICENSE.txt
        $<TARGET_FILE_DIR:EgoChessInstaller>/payload/licenses
    COMMENT "Staging installer payload (add stockfish.exe manually for full package)"
    DEPENDS EgoChess EgoChessInstaller
)
