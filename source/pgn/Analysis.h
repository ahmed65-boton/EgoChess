#pragma once
#include "PGN.h"
#include "UCIEngine.h"
#include <thread>
#include <atomic>
#include <mutex>
#include <functional>

namespace egochess {

// Runs analysis of a PGNGame on a background thread using a borrowed UCIEngine while play is paused.
// Does not touch UI objects. Caller polls or uses callbacks.
class Analyzer {
public:
    explicit Analyzer(UCIEngine& engine) : engine_(engine) {}
    ~Analyzer();

    bool start(const std::string& engine_path);
    void stop();

    // Queue a game for analysis. Returns false if busy.
    bool analyze(const PGNGame& game, int depth = 12, int multipv = 2,
                 std::function<void(int ply, double cp, std::string best, std::string label)> on_ply = {},
                 std::function<void(PGNGame)> on_done = {});

    bool is_busy() const { return busy_.load(); }
    void cancel();

    PGNGame last_result() const;

private:
    UCIEngine& engine_;
    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> busy_{false};
    std::atomic<bool> cancel_{false};
    mutable std::mutex mtx_;
    PGNGame result_;
    std::function<void(int,double,std::string,std::string)> on_ply_;
    std::function<void(PGNGame)> on_done_;
    PGNGame pending_;
    int depth_ = 12;
    int multipv_ = 2;

    void worker_loop();
    void run_analysis();
};

struct EvalGraph {
    std::vector<double> cps;
    void clear() { cps.clear(); }
    void add(double cp) { cps.push_back(cp); }
};

} // namespace egochess
