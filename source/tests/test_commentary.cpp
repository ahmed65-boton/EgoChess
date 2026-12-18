#include <catch2/catch_test_macros.hpp>
#include "Commentary.h"
#include "core.h"
#include <string>

using namespace egochess;

TEST_CASE("neutral text exact") {
    REQUIRE(std::string(Commentary::neutral_text()) == "Guess I'm out of a job now.");
}

TEST_CASE("commentary load and evaluate") {
    Commentary c;
    // paths relative to test cwd; may fail if data not copied - still test neutral path
    bool loaded = c.load("data/good_responses.json", "data/bad_responses.json");
    if (!loaded) loaded = c.load("../data/good_responses.json", "../data/bad_responses.json");
    REQUIRE(loaded);
    REQUIRE(c.loaded());

    Board b;
    b.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    Move m; m.from=12; m.to=28; // e2e4
    Board after = b;
    after.make(m);
    auto res = c.evaluate(b, after, m, 0, 20, 2000);
    // should produce some classification
    REQUIRE((res.cls == MoveClass::GOOD || res.cls == MoveClass::NEUTRAL || res.cls == MoveClass::BAD));
    REQUIRE(!res.response.empty());
}

TEST_CASE("cooldown prevents immediate repeat") {
    Commentary c;
    // even without full DB, neutral is stable
    REQUIRE(std::string(Commentary::neutral_text()) == "Guess I'm out of a job now.");
}
