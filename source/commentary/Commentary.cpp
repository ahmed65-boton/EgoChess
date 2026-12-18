#include "Commentary.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <algorithm>
#include <cstdlib>

namespace egochess {

using json = nlohmann::json;

bool Commentary::load(const std::string& good_path, const std::string& bad_path) {
    auto load_one = [](const std::string& path, std::vector<ResponseEntry>& out) -> bool {
        std::ifstream in(path);
        if (!in) return false;
        json j;
        try { in >> j; } catch (...) { return false; }
        if (!j.is_array()) return false;
        out.clear();
        out.reserve(j.size());
        for (auto& e : j) {
            ResponseEntry r;
            r.id = e.value("id", "");
            r.elo_min = e.value("elo_min", 0);
            r.elo_max = e.value("elo_max", 3500);
            r.weight = e.value("weight", 1);
            r.text = e.value("text", "");
            if (e.contains("required_tags") && e["required_tags"].is_array())
                for (auto& t : e["required_tags"]) r.required_tags.push_back(t.get<std::string>());
            if (e.contains("bonus_tags") && e["bonus_tags"].is_array())
                for (auto& t : e["bonus_tags"]) r.bonus_tags.push_back(t.get<std::string>());
            if (!r.id.empty() && !r.text.empty()) out.push_back(std::move(r));
        }
        return !out.empty();
    };
    if (!load_one(good_path, good_)) return false;
    if (!load_one(bad_path, bad_)) return false;
    loaded_ = true;
    return true;
}

void Commentary::push_cooldown(const std::string& id) {
    recent_[recent_pos_ % COOLDOWN] = id;
    ++recent_pos_;
}

bool Commentary::in_cooldown(const std::string& id) const {
    for (int i = 0; i < COOLDOWN; ++i)
        if (recent_[i] == id) return true;
    return false;
}

std::vector<MoveEvent> Commentary::detect_events(const Board& before, const Board& after,
                                                  const Move& m, int delta_cp) const {
    std::vector<MoveEvent> ev;
    Piece moving = before.at(m.from);
    Piece captured = before.at(m.to);
    if (m.is_ep) captured = make_piece(before.opponent(), PAWN);

    // capture
    if (captured != EMPTY) {
        MoveEvent e;
        e.tag = "material";
        if (type_of(captured) == QUEEN) e.explanation = "Queen captured.";
        else if (type_of(captured) == ROOK) e.explanation = "Rook captured.";
        else e.explanation = "Material exchanged or won.";
        ev.push_back(e);
    }

    // check
    if (after.in_check(after.side)) {
        MoveEvent e;
        e.tag = "tactical";
        e.explanation = "Gave check.";
        ev.push_back(e);
    }

    // promotion
    if (m.promo != NO_PIECE) {
        MoveEvent e;
        e.tag = "tactical";
        e.explanation = "Pawn promoted.";
        ev.push_back(e);
    }

    // castling
    if (m.is_castle) {
        MoveEvent e;
        e.tag = "king_safety";
        e.explanation = "Castled.";
        ev.push_back(e);
    }

    // large swing
    if (delta_cp >= 150) {
        MoveEvent e;
        e.tag = "tactical";
        e.explanation = "Significant evaluation gain.";
        ev.push_back(e);
    } else if (delta_cp <= -150) {
        MoveEvent e;
        e.tag = "tactical";
        e.explanation = "Significant evaluation loss.";
        ev.push_back(e);
    }

    // hanging style: moved into attack without capture value (simple)
    if (captured == EMPTY && delta_cp <= -80) {
        MoveEvent e;
        e.tag = "blunder";
        e.explanation = "Move appears to lose substantial value.";
        ev.push_back(e);
    }

    if (ev.empty()) {
        MoveEvent e;
        e.tag = "quiet";
        e.explanation = "Quiet positional move.";
        ev.push_back(e);
    }
    return ev;
}

MoveClass Commentary::classify(int delta_cp, const std::vector<MoveEvent>& events) const {
    // more than cp alone: event tags influence
    bool has_blunder = false, has_tactical_gain = false;
    for (auto& e : events) {
        if (e.tag == "blunder") has_blunder = true;
        if (e.tag == "tactical" && delta_cp > 50) has_tactical_gain = true;
    }
    if (has_blunder || delta_cp <= -120) return MoveClass::BAD;
    if (has_tactical_gain || delta_cp >= 80) return MoveClass::GOOD;
    if (delta_cp <= -40) return MoveClass::BAD;
    if (delta_cp >= 30) return MoveClass::GOOD;
    return MoveClass::NEUTRAL;
}

std::string Commentary::pick_response(MoveClass cls, const std::vector<MoveEvent>& events, int elo) {
    if (cls == MoveClass::NEUTRAL) return neutral_text();

    const auto& pool = (cls == MoveClass::GOOD) ? good_ : bad_;
    if (pool.empty()) return neutral_text();

    // collect tags from events
    std::vector<std::string> tags;
    for (auto& e : events) tags.push_back(e.tag);

    // score candidates
    struct Cand { int score; size_t idx; };
    std::vector<Cand> cands;
    for (size_t i = 0; i < pool.size(); ++i) {
        const auto& r = pool[i];
        if (elo < r.elo_min || elo > r.elo_max) continue;
        if (in_cooldown(r.id)) continue;
        // required tags must be subset of event tags (or empty required)
        bool ok = true;
        for (auto& req : r.required_tags) {
            if (std::find(tags.begin(), tags.end(), req) == tags.end()) { ok = false; break; }
        }
        if (!ok) continue;
        int sc = r.weight * 10;
        for (auto& b : r.bonus_tags)
            if (std::find(tags.begin(), tags.end(), b) != tags.end()) sc += 5;
        cands.push_back({sc, i});
    }
    if (cands.empty()) {
        // fallback: any not in cooldown, ignore tags
        for (size_t i = 0; i < pool.size(); ++i) {
            if (!in_cooldown(pool[i].id) && elo >= pool[i].elo_min && elo <= pool[i].elo_max)
                cands.push_back({pool[i].weight, i});
        }
    }
    if (cands.empty()) return neutral_text();

    // weighted pick deterministic from elo + event hash
    int total = 0;
    for (auto& c : cands) total += c.score;
    if (total <= 0) total = 1;
    uint32_t h = (uint32_t)elo;
    for (auto& t : tags) for (char ch : t) h = h * 131 + (uint8_t)ch;
    int pick = (int)(h % (uint32_t)total);
    for (auto& c : cands) {
        pick -= c.score;
        if (pick < 0) {
            push_cooldown(pool[c.idx].id);
            return pool[c.idx].text;
        }
    }
    push_cooldown(pool[cands.back().idx].id);
    return pool[cands.back().idx].text;
}

CommentaryResult Commentary::evaluate(const Board& before, const Board& after, const Move& m,
                                      int score_before_cp, int score_after_cp, int player_elo) {
    CommentaryResult res;
    // delta from mover's perspective: after score is for side to move after the move
    // approximate: positive delta_cp means good for the side that just moved
    int delta = score_after_cp - score_before_cp;
    // if side flipped, invert for the mover
    // (caller should pass scores relative to the mover or we normalize here)
    // Simple convention: scores are always White-positive. Adjust by mover color.
    Color mover = before.side;
    if (mover == BLACK) delta = -delta;

    res.events = detect_events(before, after, m, delta);
    res.cls = classify(delta, res.events);
    res.response = pick_response(res.cls, res.events, player_elo);
    res.response_id = ""; // filled only if we tracked; optional
    return res;
}

}
