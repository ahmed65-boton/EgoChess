#!/usr/bin/env python3
"""Deterministic generator for EgoChess response databases.
Produces good_responses.json (50000) and bad_responses.json (50000).
Schema: id, elo_min, elo_max, required_tags, bonus_tags, weight, text
Run: python generate_responses.py [--out DIR]
"""
import json
import hashlib
import argparse
import os
import sys

GOOD_TEMPLATES = [
    "Nice {event}. Even a {elo_band} player would be proud.",
    "That {event} actually worked. Shocking.",
    "Clean {event}. The pieces almost looked coordinated.",
    "Respectable {event}. Don't get used to the praise.",
    "A solid {event}. The board briefly made sense.",
    "Well-timed {event}. Dignity temporarily restored.",
    "That {event} had intent. Rare these days.",
    "Competent {event}. The engine might even notice.",
    "A proper {event}. Enjoy the fleeting competence.",
    "Effective {event}. The opponent felt that one.",
]

BAD_TEMPLATES = [
    "That {event} hurt. Even the pawns looked embarrassed.",
    "Spectacular {event}. The rating graph just sighed.",
    "A classic {event}. Future you will deny this happened.",
    "Bold {event}. Boldly wrong.",
    "That {event} will be studied as a cautionary tale.",
    "Inspired {event}. Inspired the opponent, mostly.",
    "A memorable {event}. For all the wrong reasons.",
    "Creative {event}. Creativity is not always a virtue.",
    "That {event} accelerated the dignity loss curve.",
    "Textbook {event}. From the chapter on self-sabotage.",
]

EVENTS_GOOD = ["tactical shot", "positional squeeze", "accurate defense", "quiet improvement", "forcing sequence", "central breakthrough", "king safety move", "pawn break", "piece activation", "prophylaxis"]
EVENTS_BAD = ["blunder", "oversight", "hanging piece", "weakening move", "missed tactic", "self-pin", "king walk into fire", "pawn leak", "miscalculation", "hope chess"]

ELO_BANDS = [(0, 1200), (1200, 1600), (1600, 2000), (2000, 2400), (2400, 2800), (2800, 3500)]
TAGS_POOL = ["tactical", "positional", "endgame", "opening", "king_safety", "material", "initiative", "defense", "attack", "quiet"]

def seeded_hash(s: str) -> int:
    return int(hashlib.sha256(s.encode()).hexdigest()[:16], 16)

def make_entry(kind: str, idx: int) -> dict:
    seed = f"{kind}-{idx}"
    h = seeded_hash(seed)
    templates = GOOD_TEMPLATES if kind == "good" else BAD_TEMPLATES
    events = EVENTS_GOOD if kind == "good" else EVENTS_BAD
    tmpl = templates[h % len(templates)]
    event = events[(h // 7) % len(events)]
    band = ELO_BANDS[(h // 13) % len(ELO_BANDS)]
    elo_label = f"{band[0]}-{band[1]}"
    text = tmpl.format(event=event, elo_band=elo_label)
    # unique-ish variation
    suffix_n = (h // 17) % 20
    if suffix_n > 0:
        text += f" ({suffix_n})"
    n_req = 1 + (h % 3)
    n_bonus = h % 3
    req = []
    bonus = []
    for i in range(n_req):
        req.append(TAGS_POOL[(h // (19 + i*3)) % len(TAGS_POOL)])
    for i in range(n_bonus):
        t = TAGS_POOL[(h // (29 + i*5)) % len(TAGS_POOL)]
        if t not in req:
            bonus.append(t)
    weight = 1 + (h % 10)
    return {
        "id": f"{kind[0].upper()}{idx:05d}",
        "elo_min": band[0],
        "elo_max": band[1],
        "required_tags": sorted(set(req)),
        "bonus_tags": sorted(set(bonus)),
        "weight": weight,
        "text": text
    }

def generate(kind: str, count: int):
    seen_text = set()
    seen_id = set()
    entries = []
    idx = 0
    attempts = 0
    while len(entries) < count and attempts < count * 3:
        e = make_entry(kind, idx)
        idx += 1
        attempts += 1
        if e["id"] in seen_id or e["text"] in seen_text:
            # force unique by appending counter
            e["text"] = e["text"] + f" #{idx}"
            e["id"] = f"{kind[0].upper()}{idx:05d}"
        if e["id"] in seen_id or e["text"] in seen_text:
            continue
        seen_id.add(e["id"])
        seen_text.add(e["text"])
        entries.append(e)
    return entries

def validate(entries, kind, expected):
    assert len(entries) == expected, f"{kind} count {len(entries)} != {expected}"
    ids = [e["id"] for e in entries]
    texts = [e["text"] for e in entries]
    assert len(ids) == len(set(ids)), f"{kind} duplicate ids"
    assert len(texts) == len(set(texts)), f"{kind} duplicate texts"
    for e in entries:
        assert "id" in e and "elo_min" in e and "elo_max" in e
        assert "required_tags" in e and "bonus_tags" in e
        assert "weight" in e and "text" in e
        assert e["elo_min"] <= e["elo_max"]
        assert e["weight"] >= 1
        assert isinstance(e["text"], str) and len(e["text"]) > 0
    return True

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="data", help="output directory")
    ap.add_argument("--count", type=int, default=50000)
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)

    print("Generating good responses...", flush=True)
    good = generate("good", args.count)
    validate(good, "good", args.count)
    good_path = os.path.join(args.out, "good_responses.json")
    with open(good_path, "w", encoding="utf-8") as f:
        json.dump(good, f, ensure_ascii=False, separators=(",", ":"))
    print(f"Wrote {good_path} ({len(good)})", flush=True)

    print("Generating bad responses...", flush=True)
    bad = generate("bad", args.count)
    validate(bad, "bad", args.count)
    bad_path = os.path.join(args.out, "bad_responses.json")
    with open(bad_path, "w", encoding="utf-8") as f:
        json.dump(bad, f, ensure_ascii=False, separators=(",", ":"))
    print(f"Wrote {bad_path} ({len(bad)})", flush=True)

    # neutral is fixed, not stored in DB
    print("Neutral response (fixed): Guess I'm out of a job now.")
    print("Validation OK. Total unique responses:", len(good) + len(bad))
    return 0

if __name__ == "__main__":
    sys.exit(main())
