#pragma once
#include <string>
#include <array>
#include <cstddef>
namespace egochess {
// Original short motion-triggered bot chat. Only the chess move is roasted.
inline std::string ego_chat(int loss_cp,bool captured_queen,bool mate,bool won,std::size_t ply){
    if(mate)return won?"Checkmate. Fine. You earned that one.":"Checkmate. Your king declined the exit interview.";
    static const std::array<const char*,8> blunders={
        "I had a whole plan. Then you played that.",
        "That move belongs in the donation box.",
        "Even your rook looks disappointed.",
        "The evaluation bar just filed a complaint.",
        "Your strategy appears to be a surprise even to you.",
        "A bold experiment in losing material.",
        "That was a very generous gift to your opponent.",
        "Your king would like a word with management."};
    static const std::array<const char*,5> mistakes={
        "Interesting. Not in the good way.",
        "Your opponent will appreciate the courtesy.",
        "That plan needs a second draft.",
        "The board gave you options. You chose drama.",
        "We can pretend that was preparation."};
    static const std::array<const char*,5> good={
        "Wait. That was actually good.",
        "A respectable move. Don't let it go to your head.",
        "Okay, I see the idea. Annoyingly clever.",
        "That one was worth the thinking time.",
        "Finally, the pieces are working together."};
    static const std::array<const char*,5> quiet={
        "The board is watching. No pressure.",
        "Let's see where this goes.",
        "Solid enough. Now follow it up.",
        "Still in the game. Prove it.",
        "A move was made. The jury is out."};
    if(loss_cp>=180)return blunders[ply%blunders.size()];
    if(loss_cp>=65)return mistakes[ply%mistakes.size()];
    if(captured_queen)return "Your opponent just lost the queen. That was expensive.";
    if(loss_cp<=-45)return good[ply%good.size()];
    return quiet[ply%quiet.size()];
}
}
