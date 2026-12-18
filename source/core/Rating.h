#pragma once
#include <string>

namespace egochess {

enum class VisualTier {
    Premium = 0,    // high-end broadcast look
    Minimalist = 1, // clean flat
    Club = 2,       // OTB club/tournament
    Cardboard = 3   // 640x360 pixelated
};

struct RatingState {
    int elo = 3000;
    VisualTier tier = VisualTier::Premium;
    int games_played = 0;
    int losses = 0;

    void apply_loss(int opponent_elo = 2000);
    void apply_win(int opponent_elo = 2000);
    void apply_draw(int opponent_elo = 2000);
    VisualTier compute_tier() const;
    void update_tier();
    const char* tier_name() const;
};

// simple Elo delta (K=16 at high ratings)
int elo_delta(int player, int opponent, double score); // score 1=win 0.5=draw 0=loss

}
