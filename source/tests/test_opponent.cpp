#include <catch2/catch_test_macros.hpp>
#include "Opponent.h"

using namespace egochess;

TEST_CASE("calibrate engine elo") {
    int e = Opponent::calibrate_engine_elo(3000);
    REQUIRE(e <= 2800);
    REQUIRE(e >= 1350);
    e = Opponent::calibrate_engine_elo(1000);
    REQUIRE(e == 1350);
}

TEST_CASE("resign after sustained bad eval") {
    UCIEngine eng; // stub ok
    Opponent opp(eng);
    OpponentConfig cfg;
    cfg.allow_resign = true;
    cfg.resign_min_moves = 5;
    cfg.resign_threshold_cp = -500;
    opp.configure(cfg);
    for (int i=0;i<5;++i) opp.observe_eval(-100, 20, false);
    REQUIRE_FALSE(opp.wants_resign());
    opp.observe_eval(-700, 20, false);
    opp.observe_eval(-700, 21, false);
    opp.observe_eval(-700, 22, false);
    REQUIRE(opp.wants_resign());
}
