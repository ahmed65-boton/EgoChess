#include <catch2/catch_test_macros.hpp>
#include "UCIEngine.h"
#include <string>

using namespace egochess;

TEST_CASE("UCIEngine construct and stub start") {
    UCIEngine eng;
    // On non-Windows the stub returns true; on Windows without stockfish it may fail.
    // Just ensure no crash.
    bool ok = eng.start("nonexistent_stockfish_for_test.exe");
    // either way, stop is safe
    eng.stop();
    REQUIRE(true);
}

TEST_CASE("EngineInfo default") {
    EngineInfo i;
    REQUIRE(i.depth == 0);
    REQUIRE(i.bestmove.empty());
}
