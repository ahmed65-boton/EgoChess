#include "Opponent.h"
#include <algorithm>

namespace egochess {

void Opponent::configure(const OpponentConfig& cfg) {
    cfg_ = cfg;
    eng_.set_strength_elo(cfg_.target_elo);
}

void Opponent::new_game() {
    resign_ = false;
    draw_offer_ = false;
    consecutive_bad_ = 0;
    eng_.new_game();
    eng_.set_strength_elo(cfg_.target_elo);
}

void Opponent::set_position_fen(const std::string& fen) {
    eng_.set_position(fen);
}

void Opponent::request_move() {
    eng_.go_movetime(cfg_.movetime_ms, 1);
}

void Opponent::observe_eval(int score_cp_from_engine_side, int ply, bool /*engine_is_white*/) {
    if (!cfg_.allow_resign && !cfg_.allow_draw_offer) return;

    if (cfg_.allow_resign && ply >= cfg_.resign_min_moves) {
        if (score_cp_from_engine_side <= cfg_.resign_threshold_cp) {
            ++consecutive_bad_;
            if (consecutive_bad_ >= 3) resign_ = true;
        } else {
            consecutive_bad_ = 0;
        }
    }

    if (cfg_.allow_draw_offer && ply >= cfg_.draw_offer_min_moves) {
        if (std::abs(score_cp_from_engine_side) <= cfg_.draw_offer_threshold_cp) {
            draw_offer_ = true;
        }
    }
}

int Opponent::calibrate_engine_elo(int player_elo) {
    // Keep engine a bit below player so games are challenging but not hopeless
    int e = player_elo - 150;
    if (e < 1350) e = 1350;
    if (e > 2800) e = 2800;
    return e;
}

}
