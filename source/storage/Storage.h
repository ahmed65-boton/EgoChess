#pragma once
#include "core.h"
#include "PGN.h"
#include <string>
#include <vector>
#include <array>
#include <cstdint>

namespace egochess {

struct SavedGame {
    std::string id;
    std::string tc_name;       // "1+2", "3+0", ...
    int64_t timestamp = 0;     // unix seconds
    std::string white;
    std::string black;
    std::string result;        // 1-0 0-1 1/2-1/2 *
    std::string pgn;
    std::string starting_fen;
    std::vector<std::string> uci_moves;
    int rating_before = 0;
    int rating_after = 0;
    bool vs_engine = false;
    bool from_import = false;
    bool manual = false;       // true if in a manual slot
    int slot = -1;             // 0..4 within tc when manual
};

// 6 time controls x 5 manual slots
inline const char* TC_NAMES[] = {"1+2","3+0","3+2","10+0","15+10","30+0"};
inline constexpr int NUM_TC = 6;
inline constexpr int SLOTS_PER_TC = 5;
inline constexpr int MAX_RECENT = 5;

class Storage {
public:
    // root dir e.g. %LocalAppData%/EgoChess or ./saves
    bool init(const std::string& root_dir);
    const std::string& root() const { return root_; }

    // Recent human (non-bot, non-import) games, newest first, max 5
    std::vector<SavedGame> list_recent() const;
    // Manual slots for a time control name
    std::array<SavedGame, SLOTS_PER_TC> list_slots(const std::string& tc_name) const;

    // Auto-save eligible finished human game into recent ring (max 5).
    // Bot and imported games are ignored for recent.
    bool auto_save_recent(const SavedGame& g);

    // Save into manual slot. If slot occupied, returns false unless overwrite=true.
    // Never overwrites without overwrite=true (caller must confirm).
    bool save_manual(const std::string& tc_name, int slot, const SavedGame& g, bool overwrite);

    bool load_manual(const std::string& tc_name, int slot, SavedGame& out) const;
    bool load_recent(int index, SavedGame& out) const; // 0 = newest

    bool delete_manual(const std::string& tc_name, int slot);

    // Build SavedGame from current session fields
    static SavedGame make_game(const std::string& tc_name,
                               const std::vector<std::string>& uci_moves,
                               const std::string& result,
                               bool vs_engine,
                               bool from_import,
                               int rating_before,
                               int rating_after,
                               const std::string& white = "Player",
                               const std::string& black = "Player");

private:
    std::string root_;
    std::string recent_path() const;
    std::string slot_path(const std::string& tc, int slot) const;
    bool ensure_dirs() const;
    bool atomic_write(const std::string& path, const std::string& data) const;
    bool read_file(const std::string& path, std::string& out) const;
    bool write_json_game(const std::string& path, const SavedGame& g) const;
    bool read_json_game(const std::string& path, SavedGame& g) const;
    int tc_index(const std::string& name) const;
};

// Platform path helper (Windows LocalAppData preferred)
std::string default_storage_root();

}
