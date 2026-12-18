#pragma once
#include "UCIEngine.h"
#include "core.h"
#include <string>

namespace egochess {

struct OpponentConfig {
    int target_elo = 2000;
    int movetime_ms = 800;
    bool allow_resign = true;
    bool allow_draw_offer = true;
    int resign_threshold_cp = -600;   // engine score from its view
    int resign_min_moves = 12;
    int draw_offer_threshold_cp = 20; // near equal, late game
    int draw_offer_min_moves = 30;
};

class Opponent {
public:
    explicit Opponent(UCIEngine& eng) : eng_(eng) {}

    void configure(const OpponentConfig& cfg);
    const OpponentConfig& config() const { return cfg_; }

    void new_game();
    void set_position_fen(const std::string& fen);
    void request_move(); // async via engine callback

    // Call after each engine info update or bestmove; may set flags
    void observe_eval(int score_cp_from_engine_side, int ply, bool engine_is_white);

    bool wants_resign() const { return resign_; }
    bool wants_draw_offer() const { return draw_offer_; }
    void clear_offers() { resign_ = false; draw_offer_ = false; }

    // Calibration helper: map displayed player rating band to engine Elo
    static int calibrate_engine_elo(int player_elo);

private:
    UCIEngine& eng_;
    OpponentConfig cfg_;
    bool resign_ = false;
    bool draw_offer_ = false;
    int consecutive_bad_ = 0;
};

}
