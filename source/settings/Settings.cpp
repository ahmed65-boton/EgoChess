#include "Settings.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <algorithm>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#endif

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace egochess {

std::string Settings::default_path() {
#ifdef _WIN32
    wchar_t* path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        char narrow[MAX_PATH];
        WideCharToMultiByte(CP_UTF8, 0, path, -1, narrow, MAX_PATH, nullptr, nullptr);
        CoTaskMemFree(path);
        return std::string(narrow) + "\\EgoChess\\settings.json";
    }
    return "settings.json";
#else
    const char* home = getenv("HOME");
    if (home) return std::string(home) + "/.local/share/EgoChess/settings.json";
    return "settings.json";
#endif
}

TimeControl Settings::time_control() const {
    if (tc_name == "1+2") return TC_1_2;
    if (tc_name == "3+0") return TC_3_0;
    if (tc_name == "3+2") return TC_3_2;
    if (tc_name == "10+0") return TC_10_0;
    if (tc_name == "15+10") return TC_15_10;
    if (tc_name == "30+0") return TC_30_0;
    return TC_3_2;
}

bool Settings::load(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs) return false;
    try {
        json j = json::parse(ifs);
        tc_name = j.value("tc_name", tc_name);
        sound_enabled = j.value("sound_enabled", sound_enabled);
        animations_enabled = j.value("animations_enabled", animations_enabled);
        vs_engine_default = j.value("vs_engine_default", vs_engine_default);
        volume = j.value("volume", volume);
        if (volume < 0) volume = 0;
        if (volume > 100) volume = 100;
        engine_movetime_ms = j.value("engine_movetime_ms", engine_movetime_ms);
        engine_elo = j.value("engine_elo", engine_elo);
        if(engine_elo!=0)engine_elo=std::clamp(engine_elo,1320,3190);
        show_legal_hints = j.value("show_legal_hints", show_legal_hints);
        window_w = j.value("window_w", window_w);
        window_h = j.value("window_h", window_h);
        return true;
    } catch (...) {
        return false;
    }
}

bool Settings::save(const std::string& path) const {
    try {
        fs::create_directories(fs::path(path).parent_path());
    } catch (...) {}
    json j;
    j["tc_name"] = tc_name;
    j["sound_enabled"] = sound_enabled;
    j["animations_enabled"] = animations_enabled;
    j["vs_engine_default"] = vs_engine_default;
    j["volume"] = volume;
    j["engine_movetime_ms"] = engine_movetime_ms;
    j["engine_elo"] = engine_elo;
    j["show_legal_hints"] = show_legal_hints;
    j["window_w"] = window_w;
    j["window_h"] = window_h;
    std::string tmp = path + ".tmp";
    {
        std::ofstream ofs(tmp);
        if (!ofs) return false;
        ofs << j.dump(2);
        ofs.close();
        if (!ofs) return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) return false;
    return true;
}

}
