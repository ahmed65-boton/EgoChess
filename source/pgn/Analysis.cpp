#include "Analysis.h"
#include <chrono>
#include <cmath>
#include <thread>
#include <sstream>

namespace egochess {



Analyzer::~Analyzer() { stop(); }

bool Analyzer::start(const std::string& engine_path) {
    stop();
    if (!engine_.start(engine_path)) return false;
    // wait briefly for ready
    for (int i=0; i<50 && !engine_.is_ready(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    stop_ = false;
    worker_ = std::thread([this]{ worker_loop(); });
    return engine_.is_ready() || engine_.is_running();
}

void Analyzer::stop() {
    stop_ = true;
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
    if(busy_) engine_.stop();
    busy_ = false;
}

void Analyzer::cancel() { cancel_ = true; }

bool Analyzer::analyze(const PGNGame& game, int depth, int multipv,
                       std::function<void(int,double,std::string,std::string)> on_ply,
                       std::function<void(PGNGame)> on_done) {
    if (busy_.load()) return false;
    std::lock_guard<std::mutex> lk(mtx_);
    pending_ = game;
    depth_ = depth;
    multipv_ = multipv;
    on_ply_ = std::move(on_ply);
    on_done_ = std::move(on_done);
    cancel_ = false;
    busy_ = true;
    return true;
}

PGNGame Analyzer::last_result() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return result_;
}

void Analyzer::worker_loop() {
    while (!stop_.load()) {
        if (busy_.load()) {
            run_analysis();
            busy_ = false;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
}

static EngineInfo search_depth(UCIEngine& eng,int depth,int multipv,int timeout_ms,
                               const std::atomic<bool>& cancel) {
    eng.go_depth(depth,multipv);
    auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout_ms);
    while(!cancel && eng.is_running() && std::chrono::steady_clock::now()<deadline) {
        auto info=eng.latest();
        if(!info.bestmove.empty()) return info;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    eng.stop(); // drain the reader before reusing the engine
    return {};
}

void Analyzer::run_analysis() {
    PGNGame g;
    int depth, multipv;
    std::function<void(int,double,std::string,std::string)> on_ply;
    std::function<void(PGNGame)> on_done;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        g = pending_;
        depth = depth_;
        multipv = multipv_;
        on_ply = on_ply_;
        on_done = on_done_;
    }

    Board b;
    if (!g.starting_fen.empty()) b.set_fen(g.starting_fen);
    else b.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

    engine_.new_game();
    engine_.set_option("UCI_LimitStrength","false");
    engine_.set_option("Skill Level","20");
    double prev_white_cp = 0.0;
    bool have_prev = false;

    // initial position eval
    engine_.set_position(b.get_fen(), {});
    auto info0 = search_depth(engine_, depth, multipv, 5000 + depth * 200,cancel_);
    if(info0.bestmove.empty()) { g.ok=false; g.error="Engine stopped"; }
    else {
        double cp = info0.score_cp;
        if (info0.mate) cp = info0.mate_in > 0 ? 100000 : -100000;
        // side to move is white at start usually
        if (b.side == BLACK) cp = -cp;
        prev_white_cp = cp;
        have_prev = true;
    }

    for (size_t i = 0; i < g.moves.size(); ++i) {
        if (!g.error.empty() || cancel_.load() || stop_.load()) break;

        Move m = g.moves[i].move;
        if (m.from == 0 && m.to == 0) {
            if (!apply_uci(b, g.moves[i].uci, m) && !apply_san(b, g.moves[i].san, m))
                continue;
            g.moves[i].move = m;
            g.moves[i].uci = move_to_uci(m);
        }

        Color mover = b.side;
        std::string best_before = info0.bestmove;

        b.make(m);

        engine_.set_position(b.get_fen(), {});
        auto info = search_depth(engine_, depth, multipv, 5000 + depth * 200,cancel_);

        if(info.bestmove.empty()) { g.ok=false; g.error="Analysis interrupted"; break; }
        double after_white = prev_white_cp;
        if (!info.bestmove.empty() || info.depth > 0) {
            double cp = info.score_cp;
            if (info.mate) cp = info.mate_in > 0 ? 100000.0 : -100000.0;
            // engine score is side-to-move (current b.side)
            if (b.side == BLACK) cp = -cp;
            after_white = cp;
            g.moves[i].eval_cp = after_white;
            g.moves[i].has_eval = true;
            if (info.mate) {
                g.moves[i].eval_mate = (b.side == BLACK) ? -info.mate_in : info.mate_in;
            }
            // alts from pv
            if (!info.pv.empty()) {
                std::istringstream pvs(info.pv);
                std::string u;
                while (pvs >> u) g.moves[i].alts.push_back(u);
            }
        }

        double loss = 0.0;
        if (have_prev) {
            if (mover == WHITE) loss = prev_white_cp - after_white;
            else loss = after_white - prev_white_cp;
            if (loss < 0) loss = 0;
        }
        g.moves[i].label = classify_move(loss, false);
        if (!best_before.empty() && best_before == g.moves[i].uci)
            g.moves[i].label = "BEST";

        if (on_ply) on_ply((int)i, g.moves[i].eval_cp, best_before, g.moves[i].label);

        prev_white_cp = after_white;
        have_prev = true;
        info0 = info;
    }

    {
        std::lock_guard<std::mutex> lk(mtx_);
        result_ = g;
    }
    if (on_done) on_done(g);
}

} // namespace egochess
