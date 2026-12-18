#include "PGN.h"
#include <sstream>
#include <cctype>
#include <algorithm>
#include <cmath>

namespace egochess {

static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b-1])) --b;
    return s.substr(a, b-a);
}

static bool is_result(const std::string& t) {
    return t=="1-0" || t=="0-1" || t=="1/2-1/2" || t=="*";
}

std::string move_to_uci(const Move& m) {
    std::string u;
    u += char('a' + (m.from & 7));
    u += char('1' + (m.from >> 3));
    u += char('a' + (m.to & 7));
    u += char('1' + (m.to >> 3));
    if (m.promo != NO_PIECE) {
        const char* p = "pnbrqk";
        u += p[m.promo];
    }
    return u;
}

bool apply_uci(Board& b, const std::string& uci, Move& out) {
    if (uci.size()!=4 && uci.size()!=5) return false;
    for(int i : {0,2}) if(uci[i]<'a'||uci[i]>'h'||uci[i+1]<'1'||uci[i+1]>'8') return false;
    int f = (uci[0]-'a') + ((uci[1]-'1')<<3);
    int t = (uci[2]-'a') + ((uci[3]-'1')<<3);
    if (f<0||f>63||t<0||t>63) return false;
    PieceType promo = NO_PIECE;
    if (uci.size() >= 5) {
        char c = std::tolower(uci[4]);
        if (c=='q') promo=QUEEN; else if (c=='r') promo=ROOK;
        else if (c=='b') promo=BISHOP; else if (c=='n') promo=KNIGHT;
        else return false;
    }
    auto legal = b.gen_moves(true);
    for (auto& m : legal) {
        if (m.from==f && m.to==t && m.promo==promo) {
            out = m;
            return true;
        }
    }
    return false;
}

// Minimal SAN parser: handles piece letters, captures, castling, promotion, checks ignored for matching.
bool apply_san(Board& b, const std::string& san_in, Move& out) {
    std::string san = san_in;
    // strip trailing + # ! ?
    while (!san.empty() && (san.back()=='+'||san.back()=='#'||san.back()=='!'||san.back()=='?')) san.pop_back();
    if (san.empty()) return false;
    if (san=="O-O" || san=="0-0") {
        auto legal = b.gen_moves(true);
        for (auto& m : legal) if (m.is_castle && (m.to==6 || m.to==62)) { out=m; return true; }
        return false;
    }
    if (san=="O-O-O" || san=="0-0-0") {
        auto legal = b.gen_moves(true);
        for (auto& m : legal) if (m.is_castle && (m.to==2 || m.to==58)) { out=m; return true; }
        return false;
    }

    PieceType pt = PAWN;
    size_t i = 0;
    if (std::isupper((unsigned char)san[0]) && san[0]!='O') {
        switch (san[0]) {
            case 'N': pt=KNIGHT; break; case 'B': pt=BISHOP; break;
            case 'R': pt=ROOK; break; case 'Q': pt=QUEEN; break;
            case 'K': pt=KING; break;
            default: return false;
        }
        ++i;
    }
    int from_file=-1, from_rank=-1;
    int to_file=-1, to_rank=-1;
    bool capture = false;
    PieceType promo = NO_PIECE;

    // scan remaining for disambiguation, capture, destination, promo
    std::string rest = san.substr(i);
    // promotion
    size_t eq = rest.find('=');
    if (eq != std::string::npos && eq+1 < rest.size()) {
        char c = rest[eq+1];
        if (c=='Q') promo=QUEEN; else if (c=='R') promo=ROOK;
        else if (c=='B') promo=BISHOP; else if (c=='N') promo=KNIGHT;
        rest = rest.substr(0, eq);
    }
    // also e8Q style
    if (promo==NO_PIECE && rest.size()>=2) {
        char last = rest.back();
        if (last=='Q'||last=='R'||last=='B'||last=='N') {
            if (std::islower((unsigned char)rest[rest.size()-2]) || std::isdigit((unsigned char)rest[rest.size()-2])) {
                if (last=='Q') promo=QUEEN; else if (last=='R') promo=ROOK;
                else if (last=='B') promo=BISHOP; else promo=KNIGHT;
                rest.pop_back();
            }
        }
    }

    for (char c : rest) {
        if (c=='x') { capture=true; continue; }
        if (c>='a' && c<='h') {
            if (to_file >= 0) from_file = to_file;
            to_file = c-'a';
        } else if (c>='1' && c<='8') {
            if (to_rank >= 0) from_rank = to_rank;
            to_rank = c-'1';
        }
    }
    if (to_file < 0 || to_rank < 0) return false;
    int to = to_file + (to_rank<<3);

    auto legal = b.gen_moves(true);
    std::vector<Move> candidates;
    for (auto& m : legal) {
        if (m.to != to) continue;
        if (type_of(b.at(m.from)) != pt) continue;
        if (promo != NO_PIECE && m.promo != promo) continue;
        if (promo == NO_PIECE && m.promo != NO_PIECE && pt==PAWN) continue;
        if (from_file >= 0 && (m.from&7) != from_file) continue;
        if (from_rank >= 0 && (m.from>>3) != from_rank) continue;
        candidates.push_back(m);
    }
    if (candidates.size() == 1) { out = candidates[0]; return true; }
    // if capture required, prefer captures
    if (capture && candidates.size() > 1) {
        std::vector<Move> caps;
        for (auto& m : candidates) {
            if (!b.is_empty(m.to) || m.is_ep) caps.push_back(m);
        }
        if (caps.size()==1) { out=caps[0]; return true; }
    }
    return false;
}

std::string move_to_san(const Board& b, const Move& m) {
    Board after=b;
    after.make(m);
    std::string suffix=after.in_check(after.side) ? (after.is_checkmate()?"#":"+") : "";
    if (m.is_castle) {
        if (m.to==6 || m.to==62) return "O-O"+suffix;
        return "O-O-O"+suffix;
    }
    Piece p = b.at(m.from);
    PieceType pt = type_of(p);
    std::string s;
    if (pt != PAWN) {
        const char* letters = "PNBRQK";
        s += letters[pt];
    }
    // disambiguation
    auto legal = b.gen_moves(true);
    bool need_file=false, need_rank=false, others=false;
    for (auto& o : legal) {
        if (o.from==m.from && o.to==m.to && o.promo==m.promo) continue;
        if (o.to==m.to && type_of(b.at(o.from))==pt && o.promo==m.promo) {
            others=true;
            if ((o.from&7)==(m.from&7)) need_rank=true;
            if ((o.from>>3)==(m.from>>3)) need_file=true;
        }
    }
    if (others) {
        if (need_file || !need_rank) s += char('a'+(m.from&7));
        if (need_rank) s += char('1'+(m.from>>3));
    } else if (pt==PAWN && (m.is_ep || !b.is_empty(m.to))) {
        s += char('a'+(m.from&7));
    }
    if (m.is_ep || !b.is_empty(m.to)) s += 'x';
    s += char('a'+(m.to&7));
    s += char('1'+(m.to>>3));
    if (m.promo != NO_PIECE) {
        const char* pr = "PNBRQK";
        s += '=';
        s += pr[m.promo];
    }
    return s+suffix;
}

static void skip_ws(const std::string& t, size_t& i) {
    while (i < t.size() && std::isspace((unsigned char)t[i])) ++i;
}

static bool parse_tags(const std::string& t, size_t& i, PGNGame& g) {
    while (true) {
        skip_ws(t, i);
        if (i >= t.size() || t[i] != '[') break;
        ++i;
        skip_ws(t, i);
        std::string name;
        while (i < t.size() && !std::isspace((unsigned char)t[i]) && t[i]!=']') name += t[i++];
        skip_ws(t, i);
        if (i >= t.size() || t[i] != '"') return false;
        ++i;
        std::string val;
        while (i < t.size() && t[i] != '"') {
            if (t[i]=='\\' && i+1 < t.size()) { val += t[++i]; ++i; continue; }
            val += t[i++];
        }
        if (i >= t.size()) return false;
        ++i; // "
        skip_ws(t, i);
        if (i < t.size() && t[i]==']') ++i;
        g.tags[name] = val;
        if (name == "FEN") g.starting_fen = val;
        if (name == "Result") g.result = val;
    }
    return true;
}

static std::string next_token(const std::string& t, size_t& i) {
    skip_ws(t, i);
    if (i >= t.size()) return "";
    if (t[i]=='{') {
        ++i;
        std::string c;
        while (i < t.size() && t[i]!='}') c += t[i++];
        if (i < t.size()) ++i;
        return "{" + c + "}";
    }
    if (t[i]==';') {
        while(i<t.size() && t[i]!='\n') ++i;
        return "{}";
    }
    if (t[i]=='(') {
        ++i;
        std::string c;
        int depth=1;
        while (i < t.size() && depth>0) {
            if (t[i]=='(') ++depth;
            else if (t[i]==')') --depth;
            if (depth>0) c += t[i];
            ++i;
        }
        return "(" + c + ")";
    }
    std::string tok;
    while (i < t.size() && !std::isspace((unsigned char)t[i]) && t[i]!=';' && t[i]!='{' && t[i]!='(' && t[i]!='[') {
        tok += t[i++];
    }
    return tok;
}

bool parse_pgn_one(const std::string& text, PGNGame& out) {
    out = PGNGame{};
    size_t i = 0;
    if (!parse_tags(text, i, out)) { out.error="tag parse fail"; return false; }
    Board b;
    if (!out.starting_fen.empty()) {
        if (!b.set_fen(out.starting_fen)) { out.error="bad FEN"; return false; }
    } else {
        b.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        out.starting_fen = b.get_fen();
    }
    while (true) {
        std::string tok = next_token(text, i);
        if (tok.empty()) break;
        if (tok[0]=='{' || tok[0]=='(') {
            if (!out.moves.empty() && tok[0]=='{') {
                out.moves.back().comment = tok.substr(1, tok.size()-2);
            }
            continue;
        }
        if (is_result(tok)) { out.result = tok; break; }
        if(tok.front()=='$') continue;
        if(std::isdigit((unsigned char)tok.front()) && tok.find('.')!=std::string::npos) {
            tok.erase(0,tok.find_last_of('.')+1);
            if(tok.empty()) continue;
        }
        // skip move numbers like 1. 1... 12.
        bool all_num = true;
        for (char c : tok) if (!std::isdigit((unsigned char)c) && c!='.') all_num=false;
        if (all_num) continue;

        Move m;
        if (!apply_san(b, tok, m)) {
            // try as UCI
            if (!apply_uci(b, tok, m)) {
                out.error = "illegal/unknown move: " + tok;
                return false;
            }
        }
        PGNMove pm;
        pm.san = move_to_san(b,m);
        pm.uci = move_to_uci(m);
        pm.move = m;
        b.make(m);
        out.moves.push_back(pm);
    }
    if (out.result.empty()) out.result = "*";
    out.ok = true;
    return true;
}

int parse_pgn(const std::string& text, std::vector<PGNGame>& out) {
    out.clear();
    std::istringstream input(text);
    std::string line, chunk;
    bool moves=false;
    auto flush=[&]{
        PGNGame game;
        if(parse_pgn_one(chunk,game) && !game.moves.empty()) out.push_back(std::move(game));
        moves=false; chunk.clear();
    };
    while(std::getline(input,line)) {
        auto t=trim(line);
        if(t.empty()) continue;
        if(t.front()=='[' && moves) flush();
        if(t.front()!='[' && t.front()!=';') moves=true;
        chunk+=line+"\n";
    }
    if(moves) flush();
    return (int)out.size();
}

std::string export_pgn(const PGNGame& g) {
    std::ostringstream os;
    // required tags first
    auto emit = [&](const std::string& k, const std::string& v) {
        os << "[" << k << " \"";
        for(char c:v){
            if(c=='"' || c=='\\')os << '\\';
            os << c;
        }
        os << "\"]\n";
    };
    if (g.tags.count("Event")) emit("Event", g.tags.at("Event"));
    else emit("Event", "EgoChess");
    if (g.tags.count("Site")) emit("Site", g.tags.at("Site"));
    else emit("Site", "?");
    if (g.tags.count("Date")) emit("Date", g.tags.at("Date"));
    else emit("Date", "????.??.??");
    if (g.tags.count("Round")) emit("Round", g.tags.at("Round"));
    else emit("Round", "?");
    if (g.tags.count("White")) emit("White", g.tags.at("White"));
    else emit("White", "?");
    if (g.tags.count("Black")) emit("Black", g.tags.at("Black"));
    else emit("Black", "?");
    emit("Result", g.result.empty() ? "*" : g.result);
    for (auto& kv : g.tags) {
        if (kv.first=="Event"||kv.first=="Site"||kv.first=="Date"||kv.first=="Round"||
            kv.first=="FEN"||kv.first=="SetUp"||kv.first=="White"||kv.first=="Black"||kv.first=="Result") continue;
        emit(kv.first, kv.second);
    }
    if (!g.starting_fen.empty() && g.starting_fen.find("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -")==std::string::npos) {
        emit("FEN", g.starting_fen);
        emit("SetUp", "1");
    }
    os << "\n";
    Board initial;
    if(!g.starting_fen.empty()) initial.set_fen(g.starting_fen);
    int mn = initial.fullmove;
    bool white=initial.side==WHITE;
    for (size_t i=0; i<g.moves.size(); ++i) {
        if (white) os << mn << ". ";
        else { if(i==0) os << mn << "... "; ++mn; }
        white=!white;
        os << g.moves[i].san;
        if (!g.moves[i].label.empty()) {
            // simple NAG mapping
            if (g.moves[i].label=="BEST" || g.moves[i].label=="GOOD") os << "!";
            else if (g.moves[i].label=="INACCURACY") os << "?";
            else if (g.moves[i].label=="MISTAKE") os << "??";
            else if (g.moves[i].label=="BLUNDER") os << "??";
        }
        if (g.moves[i].has_eval) {
            os << " {";
            if (g.moves[i].eval_mate != 0) os << "M" << (int)g.moves[i].eval_mate;
            else os << (g.moves[i].eval_cp/100.0);
            os << "}";
        }
        if (!g.moves[i].comment.empty()) os << " {" << g.moves[i].comment << "}";
        os << " ";
    }
    os << (g.result.empty() ? "*" : g.result) << "\n";
    return os.str();
}

std::string classify_move(double cp_loss, bool is_book) {
    if (is_book) return "BOOK";
    if (cp_loss < 10) return "BEST";
    if (cp_loss < 30) return "GOOD";
    if (cp_loss < 80) return "INACCURACY";
    if (cp_loss < 200) return "MISTAKE";
    return "BLUNDER";
}

} // namespace egochess
