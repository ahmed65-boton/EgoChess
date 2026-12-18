#pragma once
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <functional>
#include <cstdint>

namespace egochess {

struct EngineInfo {
    int depth = 0;
    int multipv = 1;
    int score_cp = 0;
    bool mate = false;
    int mate_in = 0;
    std::string pv;
    std::string bestmove;
};

class UCIEngine {
public:
    UCIEngine();
    ~UCIEngine();

    // path to stockfish.exe (or "stockfish" if in PATH)
    bool start(const std::string& exe_path = "stockfish.exe");
    void stop();
    bool is_running() const { return running_; }
    bool is_ready() const { return ready_; }

    void new_game();
    void set_position(const std::string& fen, const std::vector<std::string>& moves = {});
    void set_option(const std::string& name, const std::string& value);
    void go_depth(int depth, int multipv = 1);
    void go_movetime(int ms, int multipv = 1);
    void go_infinite(int multipv = 1);
    void stop_search();

    // Approximate Elo / strength (uses UCI_LimitStrength + UCI_Elo when available,
    // falls back to Skill Level). Not random move selection.
    void set_strength_elo(int elo); // clamp 1350..3190 typical Stockfish range
    int strength_elo() const { return strength_elo_; }

    // latest info (thread-safe snapshot)
    EngineInfo latest() const;
    void clear_info();

    // callback when bestmove received (called from worker)
    void set_bestmove_callback(std::function<void(const std::string&)> cb);

    // recover after crash
    bool recover();

private:
    void worker_loop();
    void write_line(const std::string& line);
    bool read_line(std::string& out);
    void handle_line(const std::string& line);
    void parse_info(const std::string& line);
    void kill_process();

#ifdef _WIN32
    void* proc_handle_ = nullptr;
    void* stdin_w_ = nullptr;
    void* stdout_r_ = nullptr;
#else
    // stub for non-Windows build (tests compile)
    int dummy_ = 0;
#endif

    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> ready_{false};
    std::atomic<bool> searching_{false};
    std::atomic<bool> stop_flag_{false};
    mutable std::mutex info_mtx_;
    EngineInfo info_;
    std::function<void(const std::string&)> bestmove_cb_;
    std::string exe_path_;
    int restart_count_ = 0;
    int strength_elo_ = 2000;
};

}
