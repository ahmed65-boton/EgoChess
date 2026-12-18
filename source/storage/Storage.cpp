#include "Storage.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <random>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#endif

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace egochess {

std::string default_storage_root() {
#ifdef _WIN32
    wchar_t* path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        char narrow[MAX_PATH];
        WideCharToMultiByte(CP_UTF8, 0, path, -1, narrow, MAX_PATH, nullptr, nullptr);
        CoTaskMemFree(path);
        return std::string(narrow) + "\\EgoChess";
    }
    return "saves";
#else
    const char* home = getenv("HOME");
    if (home) return std::string(home) + "/.local/share/EgoChess";
    return "saves";
#endif
}

static int64_t now_unix() {
    return (int64_t)std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

static std::string make_id() {
    static std::mt19937_64 rng{(uint64_t)now_unix()};
    std::uniform_int_distribution<uint64_t> dist;
    char buf[32];
    snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)dist(rng));
    return buf;
}

bool Storage::init(const std::string& root_dir) {
    root_ = root_dir.empty() ? default_storage_root() : root_dir;
    return ensure_dirs();
}

bool Storage::ensure_dirs() const {
    std::error_code ec;
    fs::create_directories(root_ + "/recent", ec);
    for (int i = 0; i < NUM_TC; ++i) {
        fs::create_directories(root_ + "/slots/" + TC_NAMES[i], ec);
    }
    return true;
}

std::string Storage::recent_path() const { return root_ + "/recent/recent.json"; }

std::string Storage::slot_path(const std::string& tc, int slot) const {
    return root_ + "/slots/" + tc + "/slot" + std::to_string(slot) + ".json";
}

int Storage::tc_index(const std::string& name) const {
    for (int i = 0; i < NUM_TC; ++i) if (name == TC_NAMES[i]) return i;
    return -1;
}

bool Storage::atomic_write(const std::string& path, const std::string& data) const {
    std::string tmp = path + ".tmp";
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(data.data(), (std::streamsize)data.size());
        if (!ofs) return false;
        ofs.close();
        if(!ofs) return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) return false;
    return true;
}

bool Storage::read_file(const std::string& path, std::string& out) const {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    out = ss.str();
    return true;
}

bool Storage::write_json_game(const std::string& path, const SavedGame& g) const {
    json j;
    j["id"] = g.id;
    j["tc_name"] = g.tc_name;
    j["timestamp"] = g.timestamp;
    j["white"] = g.white;
    j["black"] = g.black;
    j["result"] = g.result;
    j["pgn"] = g.pgn;
    j["starting_fen"] = g.starting_fen;
    j["uci_moves"] = g.uci_moves;
    j["rating_before"] = g.rating_before;
    j["rating_after"] = g.rating_after;
    j["vs_engine"] = g.vs_engine;
    j["from_import"] = g.from_import;
    j["manual"] = g.manual;
    j["slot"] = g.slot;
    return atomic_write(path, j.dump(2));
}

bool Storage::read_json_game(const std::string& path, SavedGame& g) const {
    std::string data;
    if (!read_file(path, data)) return false;
    try {
        auto j = json::parse(data);
        g.id = j.value("id", "");
        g.tc_name = j.value("tc_name", "");
        g.timestamp = j.value("timestamp", (int64_t)0);
        g.white = j.value("white", "");
        g.black = j.value("black", "");
        g.result = j.value("result", "*");
        g.pgn = j.value("pgn", "");
        g.starting_fen = j.value("starting_fen", "");
        g.uci_moves.clear();
        if (j.contains("uci_moves") && j["uci_moves"].is_array()) {
            for (auto& u : j["uci_moves"]) g.uci_moves.push_back(u.get<std::string>());
        }
        g.rating_before = j.value("rating_before", 0);
        g.rating_after = j.value("rating_after", 0);
        g.vs_engine = j.value("vs_engine", false);
        g.from_import = j.value("from_import", false);
        g.manual = j.value("manual", false);
        g.slot = j.value("slot", -1);
        return true;
    } catch (...) {
        return false;
    }
}

SavedGame Storage::make_game(const std::string& tc_name,
                             const std::vector<std::string>& uci_moves,
                             const std::string& result,
                             bool vs_engine,
                             bool from_import,
                             int rating_before,
                             int rating_after,
                             const std::string& white,
                             const std::string& black) {
    SavedGame g;
    g.id = make_id();
    g.tc_name = tc_name;
    g.timestamp = now_unix();
    g.white = white;
    g.black = black;
    g.result = result.empty() ? "*" : result;
    g.uci_moves = uci_moves;
    g.rating_before = rating_before;
    g.rating_after = rating_after;
    g.vs_engine = vs_engine;
    g.from_import = from_import;
    g.starting_fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    // build minimal PGN
    PGNGame pg;
    pg.tags["Event"] = "EgoChess";
    pg.tags["White"] = white;
    pg.tags["Black"] = black;
    pg.tags["Result"] = g.result;
    pg.result = g.result;
    pg.starting_fen = g.starting_fen;
    Board b;
    b.set_fen(g.starting_fen);
    for (auto& u : uci_moves) {
        Move m;
        if (!apply_uci(b, u, m)) break;
        PGNMove pm;
        pm.uci = u;
        pm.san = move_to_san(b, m);
        pm.move = m;
        b.make(m);
        pg.moves.push_back(pm);
    }
    g.pgn = export_pgn(pg);
    return g;
}

bool Storage::auto_save_recent(const SavedGame& g_in) {
    // Bot games and imported PGNs do not consume recent slots
    if (g_in.vs_engine || g_in.from_import) return false;
    if (g_in.uci_moves.empty()) return false;

    ensure_dirs();
    std::vector<SavedGame> recent = list_recent();
    SavedGame g = g_in;
    g.manual = false;
    g.slot = -1;
    if (g.id.empty()) g.id = make_id();
    if (g.timestamp == 0) g.timestamp = now_unix();

    // newest first
    recent.insert(recent.begin(), g);
    if ((int)recent.size() > MAX_RECENT) recent.resize(MAX_RECENT);

    json arr = json::array();
    for (auto& r : recent) {
        json j;
        j["id"] = r.id;
        j["tc_name"] = r.tc_name;
        j["timestamp"] = r.timestamp;
        j["white"] = r.white;
        j["black"] = r.black;
        j["result"] = r.result;
        j["pgn"] = r.pgn;
        j["starting_fen"] = r.starting_fen;
        j["uci_moves"] = r.uci_moves;
        j["rating_before"] = r.rating_before;
        j["rating_after"] = r.rating_after;
        j["vs_engine"] = r.vs_engine;
        j["from_import"] = r.from_import;
        j["manual"] = false;
        j["slot"] = -1;
        arr.push_back(j);
    }
    return atomic_write(recent_path(), arr.dump(2));
}

std::vector<SavedGame> Storage::list_recent() const {
    std::vector<SavedGame> out;
    std::string data;
    if (!read_file(recent_path(), data)) return out;
    try {
        auto arr = json::parse(data);
        if (!arr.is_array()) return out;
        for (auto& j : arr) {
            SavedGame g;
            g.id = j.value("id", "");
            g.tc_name = j.value("tc_name", "");
            g.timestamp = j.value("timestamp", (int64_t)0);
            g.white = j.value("white", "");
            g.black = j.value("black", "");
            g.result = j.value("result", "*");
            g.pgn = j.value("pgn", "");
            g.starting_fen = j.value("starting_fen", "");
            g.uci_moves.clear();
            if (j.contains("uci_moves") && j["uci_moves"].is_array())
                for (auto& u : j["uci_moves"]) g.uci_moves.push_back(u.get<std::string>());
            g.rating_before = j.value("rating_before", 0);
            g.rating_after = j.value("rating_after", 0);
            g.vs_engine = j.value("vs_engine", false);
            g.from_import = j.value("from_import", false);
            g.manual = false;
            g.slot = -1;
            out.push_back(std::move(g));
        }
    } catch (...) {
        // corruption: ignore, caller may recover by rewriting
    }
    return out;
}

std::array<SavedGame, SLOTS_PER_TC> Storage::list_slots(const std::string& tc_name) const {
    std::array<SavedGame, SLOTS_PER_TC> slots{};
    if (tc_index(tc_name) < 0) return slots;
    for (int i = 0; i < SLOTS_PER_TC; ++i) {
        SavedGame g;
        if (read_json_game(slot_path(tc_name, i), g)) {
            g.manual = true;
            g.slot = i;
            slots[i] = std::move(g);
        }
    }
    return slots;
}

bool Storage::save_manual(const std::string& tc_name, int slot, const SavedGame& g_in, bool overwrite) {
    if (tc_index(tc_name) < 0 || slot < 0 || slot >= SLOTS_PER_TC) return false;
    ensure_dirs();
    std::string path = slot_path(tc_name, slot);
    if (!overwrite && fs::exists(path)) return false;
    SavedGame g = g_in;
    g.manual = true;
    g.slot = slot;
    g.tc_name = tc_name;
    if (g.id.empty()) g.id = make_id();
    if (g.timestamp == 0) g.timestamp = now_unix();
    return write_json_game(path, g);
}

bool Storage::load_manual(const std::string& tc_name, int slot, SavedGame& out) const {
    if (tc_index(tc_name) < 0 || slot < 0 || slot >= SLOTS_PER_TC) return false;
    return read_json_game(slot_path(tc_name, slot), out);
}

bool Storage::load_recent(int index, SavedGame& out) const {
    auto r = list_recent();
    if (index < 0 || index >= (int)r.size()) return false;
    out = r[index];
    return true;
}

bool Storage::delete_manual(const std::string& tc_name, int slot) {
    if (tc_index(tc_name) < 0 || slot < 0 || slot >= SLOTS_PER_TC) return false;
    std::error_code ec;
    return fs::remove(slot_path(tc_name, slot), ec) || !fs::exists(slot_path(tc_name, slot));
}

}
