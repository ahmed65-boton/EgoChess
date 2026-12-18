#include <catch2/catch_test_macros.hpp>
#include "Storage.h"
#include <filesystem>
#include <fstream>

using namespace egochess;
namespace fs = std::filesystem;

static std::string test_root() {
    return "test_saves_egochess";
}

TEST_CASE("storage init and recent auto-save human only") {
    fs::remove_all(test_root());
    Storage st;
    REQUIRE(st.init(test_root()));

    SavedGame bot = Storage::make_game("3+2", {"e2e4","e7e5"}, "1-0", true, false, 3000, 3000);
    REQUIRE_FALSE(st.auto_save_recent(bot)); // bot skipped

    SavedGame imp = Storage::make_game("3+2", {"e2e4"}, "1-0", false, true, 3000, 3000);
    REQUIRE_FALSE(st.auto_save_recent(imp)); // import skipped

    SavedGame hum = Storage::make_game("3+2", {"e2e4","e7e5","g1f3"}, "1-0", false, false, 3000, 2980, "A", "B");
    REQUIRE(st.auto_save_recent(hum));
    auto recent = st.list_recent();
    REQUIRE(recent.size() == 1);
    REQUIRE(recent[0].uci_moves.size() == 3);
    REQUIRE(recent[0].rating_after == 2980);
    REQUIRE_FALSE(recent[0].pgn.empty());

    // ring buffer max 5
    for (int i = 0; i < 6; ++i) {
        auto g = Storage::make_game("3+0", {"e2e4"}, "0-1", false, false, 2900, 2890);
        REQUIRE(st.auto_save_recent(g));
    }
    recent = st.list_recent();
    REQUIRE(recent.size() == 5);
    fs::remove_all(test_root());
}

TEST_CASE("manual slots no overwrite without flag") {
    fs::remove_all(test_root());
    Storage st;
    REQUIRE(st.init(test_root()));
    auto g1 = Storage::make_game("10+0", {"e2e4","e7e5"}, "1/2-1/2", false, false, 2500, 2500);
    REQUIRE(st.save_manual("10+0", 0, g1, false));
    auto g2 = Storage::make_game("10+0", {"d2d4"}, "1-0", false, false, 2500, 2510);
    REQUIRE_FALSE(st.save_manual("10+0", 0, g2, false)); // blocked
    REQUIRE(st.save_manual("10+0", 0, g2, true)); // overwrite ok
    SavedGame loaded;
    REQUIRE(st.load_manual("10+0", 0, loaded));
    REQUIRE(loaded.uci_moves.size() == 1);
    REQUIRE(loaded.slot == 0);
    REQUIRE(st.delete_manual("10+0", 0));
    REQUIRE_FALSE(st.load_manual("10+0", 0, loaded));
    fs::remove_all(test_root());
}

TEST_CASE("slots per tc independent") {
    fs::remove_all(test_root());
    Storage st;
    st.init(test_root());
    auto g = Storage::make_game("1+2", {"e2e4"}, "*", false, false, 2000, 2000);
    REQUIRE(st.save_manual("1+2", 2, g, false));
    auto slots12 = st.list_slots("1+2");
    REQUIRE_FALSE(slots12[2].id.empty());
    auto slots30 = st.list_slots("30+0");
    REQUIRE(slots30[2].id.empty());
    fs::remove_all(test_root());
}

TEST_CASE("corruption recovery empty recent") {
    fs::remove_all(test_root());
    Storage st;
    st.init(test_root());
    fs::create_directories(test_root() + "/recent");
    {
        std::ofstream ofs(test_root() + "/recent/recent.json");
        ofs << "{not valid json";
    }
    auto recent = st.list_recent();
    REQUIRE(recent.empty()); // recovers by returning empty
    // rewrite works
    auto g = Storage::make_game("3+2", {"e2e4"}, "1-0", false, false, 1000, 1000);
    REQUIRE(st.auto_save_recent(g));
    REQUIRE(st.list_recent().size() == 1);
    fs::remove_all(test_root());
}
