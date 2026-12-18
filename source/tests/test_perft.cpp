#include <catch2/catch_test_macros.hpp>
#include "core.h"

using namespace egochess;

TEST_CASE("perft startpos") {
    Board b;
    b.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    REQUIRE(perft(b, 1) == 20);
    REQUIRE(perft(b, 2) == 400);
    REQUIRE(perft(b, 3) == 8902);
    REQUIRE(perft(b, 4) == 197281);
}

TEST_CASE("perft kiwipete") {
    Board b;
    b.set_fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    REQUIRE(perft(b, 1) == 48);
    REQUIRE(perft(b, 2) == 2039);
    REQUIRE(perft(b, 3) == 97862);
}

TEST_CASE("perft position 3") {
    Board b;
    b.set_fen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
    REQUIRE(perft(b, 1) == 14);
    REQUIRE(perft(b, 2) == 191);
    REQUIRE(perft(b, 3) == 2812);
}

TEST_CASE("perft position 4") {
    Board b;
    b.set_fen("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1");
    REQUIRE(perft(b, 1) == 6);
    REQUIRE(perft(b, 2) == 264);
    REQUIRE(perft(b, 3) == 9467);
}

TEST_CASE("fen roundtrip start") {
    Board b;
    std::string fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    REQUIRE(b.set_fen(fen));
    auto out = b.get_fen();
    // compare board+stm+castling at least
    REQUIRE(out.find("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR") == 0);
}
