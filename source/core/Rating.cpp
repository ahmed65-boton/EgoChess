#include "Rating.h"
#include <cmath>
#include <algorithm>

namespace egochess {

int elo_delta(int player, int opponent, double score) {
    double expected = 1.0 / (1.0 + std::pow(10.0, (opponent - player) / 400.0));
    int K = (player >= 2400) ? 12 : (player >= 2000 ? 16 : 24);
    return (int)std::round(K * (score - expected));
}

void RatingState::apply_loss(int opponent_elo) {
    int d = elo_delta(elo, opponent_elo, 0.0);
    elo += d;
    if (elo < 100) elo = 100;
    ++games_played;
    ++losses;
    update_tier();
}

void RatingState::apply_win(int opponent_elo) {
    int d = elo_delta(elo, opponent_elo, 1.0);
    elo += d;
    if (elo > 3500) elo = 3500;
    ++games_played;
    update_tier();
}

void RatingState::apply_draw(int opponent_elo) {
    int d = elo_delta(elo, opponent_elo, 0.5);
    elo += d;
    if (elo < 100) elo = 100;
    if (elo > 3500) elo = 3500;
    ++games_played;
    update_tier();
}

VisualTier RatingState::compute_tier() const {
    if (elo >= 2600) return VisualTier::Premium;
    if (elo >= 2000) return VisualTier::Minimalist;
    if (elo >= 1400) return VisualTier::Club;
    return VisualTier::Cardboard;
}

void RatingState::update_tier() {
    tier = compute_tier();
}

const char* RatingState::tier_name() const {
    switch (tier) {
        case VisualTier::Premium: return "Premium Broadcast";
        case VisualTier::Minimalist: return "Minimalist";
        case VisualTier::Club: return "OTB Club";
        case VisualTier::Cardboard: return "Cardboard";
    }
    return "Unknown";
}

}
