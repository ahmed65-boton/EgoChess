#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <array>

namespace egochess {

enum Color : uint8_t { WHITE=0, BLACK=1, NO_COLOR=2 };
enum PieceType : uint8_t { PAWN=0, KNIGHT=1, BISHOP=2, ROOK=3, QUEEN=4, KING=5, NO_PIECE=6 };
enum Piece : uint8_t {
    W_PAWN=0, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
    B_PAWN=8, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING,
    EMPTY=16
};

inline Color color_of(Piece p) { return p==EMPTY ? NO_COLOR : (p < 8 ? WHITE : BLACK); }
inline PieceType type_of(Piece p) { return p==EMPTY ? NO_PIECE : static_cast<PieceType>(p & 7); }
inline Piece make_piece(Color c, PieceType t) { return static_cast<Piece>((c<<3) | t); }

struct Move {
    uint8_t from=0, to=0;
    PieceType promo=NO_PIECE;
    bool is_ep=false, is_castle=false;
    bool operator==(const Move& o) const { return from==o.from && to==o.to && promo==o.promo; }
};

struct Board {
    std::array<Piece,64> sq{};
    Color side=WHITE;
    uint8_t castling=0; // bits: 1=WK 2=WQ 4=BK 8=BQ
    int8_t ep_sq=-1;
    int halfmove=0;
    int fullmove=1;
    uint64_t hash=0;
    std::vector<uint64_t> history;

    Board();
    void clear();
    bool set_fen(const std::string& fen);
    std::string get_fen() const;
    void put(int s, Piece p);
    Piece at(int s) const { return sq[s]; }
    bool is_empty(int s) const { return sq[s]==EMPTY; }
    Color opponent() const { return side==WHITE ? BLACK : WHITE; }

    bool in_check(Color c) const;
    bool is_attacked(int s, Color by) const;
    std::vector<Move> gen_moves(bool legal_only=true) const;
    void make(const Move& m);
    void unmake(const Move& m, Piece cap, uint8_t old_castling, int8_t old_ep, int old_half, uint64_t old_hash);

    bool is_checkmate() const;
    bool is_stalemate() const;
    bool is_draw_50() const { return halfmove >= 100; }
    bool is_draw_repetition() const;
    bool is_game_over() const;

    uint64_t compute_hash() const;
};

uint64_t perft(Board& b, int depth);
const char* core_version();

// Fischer time control (milliseconds)
struct TimeControl {
    int base_ms = 0;
    int inc_ms = 0;
    const char* name = "";
};

inline const TimeControl TC_1_2  { 60*1000, 2000, "1+2" };
inline const TimeControl TC_3_0  { 180*1000, 0, "3+0" };
inline const TimeControl TC_3_2  { 180*1000, 2000, "3+2" };
inline const TimeControl TC_10_0 { 600*1000, 0, "10+0" };
inline const TimeControl TC_15_10{ 900*1000, 10000, "15+10" };
inline const TimeControl TC_30_0 { 1800*1000, 0, "30+0" };

struct Clock {
    int white_ms = 0;
    int black_ms = 0;
    int inc_ms = 0;
    Color running = WHITE;
    bool flagged = false;
    Color flag_side = NO_COLOR;
    uint64_t last_tick_ms = 0; // platform provides current time

    void start(const TimeControl& tc, uint64_t now_ms);
    void on_move(Color who_moved, uint64_t now_ms); // call after a move is made
    void tick(uint64_t now_ms); // call every frame
    bool is_flagged() const { return flagged; }
    int remaining(Color c) const { return c==WHITE ? white_ms : black_ms; }
};

}
