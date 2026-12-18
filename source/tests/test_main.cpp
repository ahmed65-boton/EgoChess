#include <catch2/catch_test_macros.hpp>
#include "core.h"
#include <string>

using namespace egochess;

TEST_CASE("core_version") {
    REQUIRE(std::string(core_version()).find("step13") != std::string::npos);
}

TEST_CASE("startpos fen") {
    Board b;
    REQUIRE(b.get_fen().find("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq") == 0);
    REQUIRE(b.side == WHITE);
    REQUIRE(b.at(0) == W_ROOK);
    REQUIRE(b.at(4) == W_KING);
    REQUIRE(b.at(60) == B_KING);
}

TEST_CASE("fen roundtrip") {
    Board b;
    std::string f = "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1";
    REQUIRE(b.set_fen(f));
    REQUIRE(b.side == BLACK);
    REQUIRE(b.ep_sq == 20);
    std::string out = b.get_fen();
    REQUIRE(out.find("4P3") != std::string::npos);
    REQUIRE(out.find(" b ") != std::string::npos);
}

TEST_CASE("legal moves startpos") {
    Board b;
    auto m = b.gen_moves(true);
    REQUIRE(m.size() == 20);
}

TEST_CASE("perft startpos d1-d3") {
    Board b;
    REQUIRE(perft(b,1) == 20);
    REQUIRE(perft(b,2) == 400);
    REQUIRE(perft(b,3) == 8902);
}

TEST_CASE("check detection") {
    Board b;
    b.set_fen("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3");
    REQUIRE(b.in_check(WHITE));
    REQUIRE(b.is_checkmate());
}

TEST_CASE("stalemate") {
    Board b;
    b.set_fen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    REQUIRE_FALSE(b.in_check(BLACK));
    REQUIRE(b.is_stalemate());
}

TEST_CASE("castling rights and move") {
    Board b;
    b.set_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    auto moves = b.gen_moves(true);
    bool found_castle=false;
    for (auto& m : moves) if (m.is_castle && m.to==6) found_castle=true;
    REQUIRE(found_castle);
    // make kingside
    Move cm; cm.from=4; cm.to=6; cm.is_castle=true;
    Piece cap=EMPTY;
    uint8_t oc=b.castling; int8_t oep=b.ep_sq; int oh=b.halfmove; uint64_t ohsh=b.hash;
    b.make(cm);
    REQUIRE(b.at(6)==W_KING);
    REQUIRE(b.at(5)==W_ROOK);
    REQUIRE(b.at(4)==EMPTY);
    REQUIRE(b.at(7)==EMPTY);
    b.unmake(cm,cap,oc,oep,oh,ohsh);
    REQUIRE(b.at(4)==W_KING);
    REQUIRE(b.at(7)==W_ROOK);
}

TEST_CASE("en passant") {
    Board b;
    b.set_fen("rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3");
    auto moves=b.gen_moves(true);
    bool found=false;
    for (auto& m : moves) if (m.is_ep && m.from==36 && m.to==43) found=true; // e5 to d6
    REQUIRE(found);
}

TEST_CASE("promotion") {
    Board b;
    b.set_fen("8/P7/8/8/8/8/8/4K2k w - - 0 1");
    auto moves=b.gen_moves(true);
    int promos=0;
    for (auto& m : moves) if (m.promo!=NO_PIECE) ++promos;
    REQUIRE(promos==4);
}

TEST_CASE("50 move draw") {
    Board b;
    b.halfmove=100;
    REQUIRE(b.is_draw_50());
}

TEST_CASE("clock start and tick") {
    Clock c;
    c.start(TC_3_0, 1000);
    REQUIRE(c.white_ms == 180000);
    REQUIRE(c.black_ms == 180000);
    REQUIRE(c.running == WHITE);
    c.tick(2000); // 1s elapsed
    REQUIRE(c.white_ms == 179000);
    REQUIRE(c.black_ms == 180000);
}

TEST_CASE("clock increment and switch") {
    Clock c;
    c.start(TC_1_2, 0);
    REQUIRE(c.inc_ms == 2000);
    c.tick(500); // 0.5s
    c.on_move(WHITE, 500);
    REQUIRE(c.white_ms == 60000 - 500 + 2000);
    REQUIRE(c.running == BLACK);
}

TEST_CASE("clock flag") {
    Clock c;
    TimeControl tiny{100, 0, "tiny"};
    c.start(tiny, 0);
    c.tick(150);
    REQUIRE(c.is_flagged());
    REQUIRE(c.flag_side == WHITE);
    REQUIRE(c.white_ms == 0);
}

TEST_CASE("time control constants") {
    REQUIRE(TC_1_2.base_ms == 60000);
    REQUIRE(TC_1_2.inc_ms == 2000);
    REQUIRE(TC_3_0.inc_ms == 0);
    REQUIRE(TC_15_10.inc_ms == 10000);
    REQUIRE(TC_30_0.base_ms == 1800000);
}

TEST_CASE("repetition ignores unavailable en passant but preserves legal captures") {
    Board a,b;
    REQUIRE(a.set_fen("4k3/8/8/8/4P3/8/8/4K3 b - e3 0 1"));
    REQUIRE(b.set_fen("4k3/8/8/8/4P3/8/8/4K3 b - - 0 1"));
    REQUIRE(a.hash==b.hash);
    REQUIRE(a.set_fen("4k3/8/8/8/3pP3/8/8/4K3 b - e3 0 1"));
    REQUIRE(b.set_fen("4k3/8/8/8/3pP3/8/8/4K3 b - - 0 1"));
    REQUIRE(a.hash!=b.hash);
}

TEST_CASE("no increment after flag fall") {
    Clock c;
    c.start(TC_1_2,0);
    c.on_move(WHITE,60001);
    REQUIRE(c.flagged);
    REQUIRE(c.white_ms==0);
}
