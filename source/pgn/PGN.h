#pragma once
#include "core.h"
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <functional>

namespace egochess {

struct PGNTag {
    std::string name;
    std::string value;
};

struct PGNMove {
    std::string san;
    std::string uci;
    Move move;
    std::string comment;
    std::string nag; // e.g. ! ? !! ??
    double eval_cp = 0.0; // centipawns, white perspective after move
    double eval_mate = 0.0; // 0 if not mate, else mate in N
    bool has_eval = false;
    std::string label; // BEST, GOOD, INACCURACY, MISTAKE, BLUNDER, BOOK, etc.
    std::vector<std::string> alts; // alternative UCI moves
};

struct PGNGame {
    std::map<std::string, std::string> tags;
    std::vector<PGNMove> moves;
    std::string result; // 1-0, 0-1, 1/2-1/2, *
    std::string starting_fen;
    bool ok = false;
    std::string error;
};

// Parse one or more games from PGN text. Returns number of games parsed.
int parse_pgn(const std::string& text, std::vector<PGNGame>& out);

// Parse single game (first one).
bool parse_pgn_one(const std::string& text, PGNGame& out);

// Export a game to PGN string.
std::string export_pgn(const PGNGame& g);

// Apply SAN or UCI move to board, fill Move.
bool apply_san(Board& b, const std::string& san, Move& out_move);
bool apply_uci(Board& b, const std::string& uci, Move& out_move);

// Generate SAN for a legal move on board (before make).
std::string move_to_san(const Board& b, const Move& m);

// Convert Move to UCI string.
std::string move_to_uci(const Move& m);

// Simple analysis result for a position/move.
struct AnalysisInfo {
    double score_cp = 0.0;
    int mate = 0;
    std::string best_uci;
    std::vector<std::string> multipv_uci;
    std::vector<double> multipv_cp;
    bool ok = false;
};

// Label a move based on centipawn loss (simple heuristics).
std::string classify_move(double cp_loss, bool is_book = false);

// Background analysis job (caller owns thread / queue).
struct AnalysisJob {
    PGNGame game;
    int depth = 12;
    int multipv = 3;
    bool cancel = false;
    std::function<void(int ply, const AnalysisInfo&)> on_move; // called per ply
    std::function<void(const PGNGame&)> on_done;
};

} // namespace egochess
