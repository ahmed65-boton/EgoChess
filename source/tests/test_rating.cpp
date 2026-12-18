#include <catch2/catch_test_macros.hpp>
#include "Rating.h"

using namespace egochess;

TEST_CASE("start at 3000 premium") {
    RatingState r;
    REQUIRE(r.elo == 3000);
    REQUIRE(r.tier == VisualTier::Premium);
    REQUIRE(std::string(r.tier_name()).find("Premium") != std::string::npos);
}

TEST_CASE("loss lowers elo and can change tier") {
    RatingState r;
    r.elo = 3000;
    for (int i=0;i<80;++i) r.apply_loss(2200);
    REQUIRE(r.elo < 3000);
    REQUIRE(r.losses == 80);
    // eventually drops tiers
    REQUIRE((r.tier != VisualTier::Premium || r.elo >= 2600));
}

TEST_CASE("tier thresholds") {
    RatingState r;
    r.elo = 2700; r.update_tier(); REQUIRE(r.tier == VisualTier::Premium);
    r.elo = 2300; r.update_tier(); REQUIRE(r.tier == VisualTier::Minimalist);
    r.elo = 1600; r.update_tier(); REQUIRE(r.tier == VisualTier::Club);
    r.elo = 1000; r.update_tier(); REQUIRE(r.tier == VisualTier::Cardboard);
}

TEST_CASE("elo delta direction") {
    int d = elo_delta(3000, 2000, 0.0); // loss to weaker
    REQUIRE(d < 0);
    d = elo_delta(2000, 3000, 1.0); // win vs stronger
    REQUIRE(d > 0);
}
