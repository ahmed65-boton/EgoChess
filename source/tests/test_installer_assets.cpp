#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <vector>
#include <string>
#include <filesystem>

namespace fs = std::filesystem;

TEST_CASE("license notices present in source tree") {
    // relative to tests working dir may vary; check common locations
    std::vector<std::string> candidates = {
        "licenses/STOCKFISH_GPLv3_NOTICE.txt",
        "../licenses/STOCKFISH_GPLv3_NOTICE.txt",
        "../../licenses/STOCKFISH_GPLv3_NOTICE.txt",
        "EgoChess/licenses/STOCKFISH_GPLv3_NOTICE.txt"
    };
    bool found = false;
    for (auto& c : candidates) {
        if (fs::exists(c)) { found = true; break; }
    }
    REQUIRE(found);
}

TEST_CASE("gpl notice mentions separate process") {
    std::string path;
    for (auto c : {"licenses/STOCKFISH_GPLv3_NOTICE.txt", "../licenses/STOCKFISH_GPLv3_NOTICE.txt", "../../licenses/STOCKFISH_GPLv3_NOTICE.txt"}) {
        if (fs::exists(c)) { path = c; break; }
    }
    if (path.empty()) { SUCCEED("skip"); return; }
    std::ifstream ifs(path);
    std::string all((std::istreambuf_iterator<char>(ifs)), {});
    REQUIRE(all.find("GPLv3") != std::string::npos);
    REQUIRE(all.find("NOT linked") != std::string::npos);
}
