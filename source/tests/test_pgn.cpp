#include <catch2/catch_test_macros.hpp>
#include "PGN.h"
#include "core.h"

using namespace egochess;

TEST_CASE("parse simple PGN") {
    const char* pgn =
        "[Event \"Test\"]\n"
        "[Result \"1-0\"]\n"
        "\n"
        "1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 1-0\n";
    PGNGame g;
    REQUIRE(parse_pgn_one(pgn, g));
    REQUIRE(g.ok);
    REQUIRE(g.moves.size() == 6);
    REQUIRE(g.result == "1-0");
    REQUIRE(g.tags["Event"] == "Test");
}

TEST_CASE("export and reparse") {
    PGNGame g;
    g.tags["White"] = "A";
    g.tags["Black"] = "B";
    g.result = "1/2-1/2";
    Board b;
    b.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    g.starting_fen = b.get_fen();
    Move m;
    REQUIRE(apply_san(b, "e4", m));
    PGNMove pm;
    pm.san = "e4";
    pm.uci = move_to_uci(m);
    pm.move = m;
    b.make(m);
    g.moves.push_back(pm);
    REQUIRE(apply_san(b, "e5", m));
    pm.san = "e5";
    pm.uci = move_to_uci(m);
    pm.move = m;
    g.moves.push_back(pm);
    std::string out = export_pgn(g);
    REQUIRE(out.find("e4") != std::string::npos);
    PGNGame g2;
    REQUIRE(parse_pgn_one(out, g2));
    REQUIRE(g2.moves.size() == 2);
}

TEST_CASE("uci and san roundtrip") {
    Board b;
    auto moves = b.gen_moves(true);
    REQUIRE_FALSE(moves.empty());
    for (auto& m : moves) {
        std::string u = move_to_uci(m);
        Move m2;
        REQUIRE(apply_uci(b, u, m2));
        REQUIRE(m2.from == m.from);
        REQUIRE(m2.to == m.to);
        std::string san = move_to_san(b, m);
        Move m3;
        REQUIRE(apply_san(b, san, m3));
        REQUIRE(m3.from == m.from);
        REQUIRE(m3.to == m.to);
    }
}

TEST_CASE("castling san") {
    Board b;
    b.set_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    Move m;
    REQUIRE(apply_san(b, "O-O", m));
    REQUIRE(m.is_castle);
    REQUIRE(m.to == 6);
}

TEST_CASE("classify_move thresholds") {
    REQUIRE(classify_move(0) == "BEST");
    REQUIRE(classify_move(20) == "GOOD");
    REQUIRE(classify_move(50) == "INACCURACY");
    REQUIRE(classify_move(100) == "MISTAKE");
    REQUIRE(classify_move(300) == "BLUNDER");
    REQUIRE(classify_move(0, true) == "BOOK");
}

TEST_CASE("multi game parse") {
    const char* pgn =
        "[Event \"G1\"]\n[Result \"1-0\"]\n\n1. e4 e5 1-0\n"
        "[Event \"G2\"]\n[Result \"0-1\"]\n\n1. d4 d5 0-1\n";
    std::vector<PGNGame> games;
    int n = parse_pgn(pgn, games);
    REQUIRE(n == 2);
    REQUIRE(games[1].moves.size()==2);
}

TEST_CASE("promotion san") {
    Board b;
    b.set_fen("8/P7/8/8/8/8/8/4K2k w - - 0 1");
    Move m;
    REQUIRE(apply_san(b, "a8=Q", m));
    REQUIRE(m.promo == QUEEN);
}

TEST_CASE("compact moves, variation, comments and checkmate") {
    PGNGame g;
    REQUIRE(parse_pgn_one("1.f3 (1.e4 e5) e5 $1 ; note\n2.g4 Qh4# 0-1",g));
    REQUIRE(g.moves.size()==4);
    REQUIRE(g.moves.back().san=="Qh4#");
    REQUIRE(export_pgn(g).find("Qh4#")!=std::string::npos);
}
TEST_CASE("reject malformed position and incomplete promotion") {
    Board b; Move m;
    REQUIRE_FALSE(b.set_fen("9/8/8/8/8/8/8/4K2k w - - 0 1"));
    REQUIRE(b.set_fen("8/P7/8/8/8/8/8/4K2k w - - 0 1"));
    REQUIRE_FALSE(apply_uci(b,"a7a8",m));
    REQUIRE(apply_uci(b,"a7a8n",m));
    REQUIRE(move_to_san(b,m)=="a8=N");
}
