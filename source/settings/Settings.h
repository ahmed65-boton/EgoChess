#pragma once
#include "core.h"
#include <string>

namespace egochess {

struct Settings {
    std::string tc_name = "3+2";
    bool sound_enabled = true;
    bool animations_enabled = true;
    bool vs_engine_default = true;
    int volume = 70; // 0..100
    int engine_movetime_ms = 700;
    int engine_elo = 0; // 0 = automatic; otherwise Stockfish 19 target Elo (1320..3190)
    bool show_legal_hints = true;
    int window_w = 1024;
    int window_h = 640;

    bool load(const std::string& path);
    bool save(const std::string& path) const;
    TimeControl time_control() const;
    static std::string default_path();
};

}
