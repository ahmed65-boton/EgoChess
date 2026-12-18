#pragma once
#include "core.h"
#include <string>
#include <vector>
#include <array>
#include <unordered_map>
#include <cstdint>

namespace egochess {

enum class MoveClass { GOOD, BAD, NEUTRAL };

struct MoveEvent {
    std::string tag;          // e.g. "tactical", "blunder"
    std::string explanation;  // 1-2 factual lines
};

struct CommentaryResult {
    MoveClass cls = MoveClass::NEUTRAL;
    std::vector<MoveEvent> events;
    std::string response;     // humorous line or exact neutral
    std::string response_id;
};

struct ResponseEntry {
    std::string id;
    int elo_min = 0, elo_max = 3500;
    std::vector<std::string> required_tags;
    std::vector<std::string> bonus_tags;
    int weight = 1;
    std::string text;
};

class Commentary {
public:
    bool load(const std::string& good_path, const std::string& bad_path);
    bool loaded() const { return loaded_; }

    // Classify using score delta (cp) + simple board events. more than cp alone.
    CommentaryResult evaluate(const Board& before, const Board& after, const Move& m,
                              int score_before_cp, int score_after_cp, int player_elo);

    // fixed neutral
    static const char* neutral_text() { return "Guess I'm out of a job now."; }

private:
    std::vector<ResponseEntry> good_;
    std::vector<ResponseEntry> bad_;
    bool loaded_ = false;

    // cooldown ring: last N response ids
    static constexpr int COOLDOWN = 32;
    std::array<std::string, COOLDOWN> recent_{};
    int recent_pos_ = 0;

    void push_cooldown(const std::string& id);
    bool in_cooldown(const std::string& id) const;

    std::vector<MoveEvent> detect_events(const Board& before, const Board& after, const Move& m,
                                         int delta_cp) const;
    MoveClass classify(int delta_cp, const std::vector<MoveEvent>& events) const;
    std::string pick_response(MoveClass cls, const std::vector<MoveEvent>& events, int elo);
};

}
