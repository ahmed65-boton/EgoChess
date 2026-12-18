#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include "Settings.h"
#include <filesystem>

using namespace egochess;
namespace fs = std::filesystem;

TEST_CASE("settings save load roundtrip") {
    fs::remove_all("test_settings_egochess");
    fs::create_directories("test_settings_egochess");
    std::string path = "test_settings_egochess/settings.json";
    Settings s;
    s.tc_name = "15+10";
    s.sound_enabled = false;
    s.animations_enabled = true;
    s.vs_engine_default = false;
    s.volume = 40;
    s.engine_movetime_ms = 500;
    s.show_legal_hints = false;
    REQUIRE(s.save(path));
    Settings s2;
    REQUIRE(s2.load(path));
    REQUIRE(s2.tc_name == "15+10");
    REQUIRE_FALSE(s2.sound_enabled);
    REQUIRE(s2.animations_enabled);
    REQUIRE_FALSE(s2.vs_engine_default);
    REQUIRE(s2.volume == 40);
    REQUIRE(s2.engine_movetime_ms == 500);
    REQUIRE_FALSE(s2.show_legal_hints);
    auto tc = s2.time_control();
    REQUIRE(tc.base_ms == TC_15_10.base_ms);
    REQUIRE(tc.inc_ms == TC_15_10.inc_ms);
    fs::remove_all("test_settings_egochess");
}

TEST_CASE("settings load missing file fails cleanly") {
    Settings s;
    REQUIRE_FALSE(s.load("definitely_missing_egochess_settings_xyz.json"));
    REQUIRE(s.tc_name == "3+2"); // defaults retained
}

TEST_CASE("settings volume clamp") {
    fs::create_directories("test_settings_egochess");
    std::string path = "test_settings_egochess/vol.json";
    {
        std::ofstream ofs(path);
        ofs << "{\"volume\": 999, \"tc_name\": \"1+2\"}";
    }
    Settings s;
    REQUIRE(s.load(path));
    REQUIRE(s.volume == 100);
    fs::remove_all("test_settings_egochess");
}
