#include "core.h"
#include <cctype>
#include <sstream>
#include <algorithm>
#include <cstdlib>

namespace egochess {

static const int knight_d[] = {-17,-15,-10,-6,6,10,15,17};
static const int king_d[] = {-9,-8,-7,-1,1,7,8,9};
static const int bishop_d[] = {-9,-7,7,9};
static const int rook_d[] = {-8,-1,1,8};

static bool on_board(int s) { return s>=0 && s<64; }
static int file_of(int s) { return s&7; }
static int rank_of(int s) { return s>>3; }
static bool same_file(int a, int b) { return file_of(a)==file_of(b); }
static bool same_rank(int a, int b) { return rank_of(a)==rank_of(b); }

Board::Board() { clear(); set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }

void Board::clear() {
    sq.fill(EMPTY);
    side=WHITE; castling=0; ep_sq=-1; halfmove=0; fullmove=1;
    history.clear(); hash=0;
}

void Board::put(int s, Piece p) { sq[s]=p; }

bool Board::set_fen(const std::string& fen) {
    clear();
    std::istringstream ss(fen);
    std::string board, stm, cast, ep;
    int hm=0, fm=1;
    if (!(ss >> board >> stm >> cast >> ep >> hm >> fm)) {
        // try without clocks
        ss.clear(); ss.str(fen);
        if (!(ss >> board >> stm >> cast >> ep)) return false;
    }
    if (stm!="w" && stm!="b" && stm!="W" && stm!="B") return false;
    if(hm<0 || hm>1000000 || fm<1 || fm>1000000) return false;
    int s=56, files=0, rank=7;
    for (char c : board) {
        if (c=='/') { if (files!=8 || rank==0) return false; files=0; s=8*--rank; continue; }
        if (c>='1' && c<='8') { files+=c-'0'; if(files>8) return false; s+=c-'0'; continue; }
        if (++files>8 || (unsigned char)c>=128) return false;
        PieceType pt=NO_PIECE;
        switch (std::tolower(c)) {
            case 'p': pt=PAWN; break; case 'n': pt=KNIGHT; break; case 'b': pt=BISHOP; break;
            case 'r': pt=ROOK; break; case 'q': pt=QUEEN; break; case 'k': pt=KING; break;
            default: return false;
        }
        Color col = std::isupper(c) ? WHITE : BLACK;
        put(s, make_piece(col, pt));
        ++s;
    }
    if (rank || files!=8 || std::count(sq.begin(),sq.end(),W_KING)!=1 ||
        std::count(sq.begin(),sq.end(),B_KING)!=1) return false;
    side = (stm=="w" || stm=="W") ? WHITE : BLACK;
    castling=0;
    for (char c : cast) {
        if (c=='K') castling|=1; else if (c=='Q') castling|=2;
        else if (c=='k') castling|=4; else if (c=='q') castling|=8;
    }
    if (ep!="-" && ep.size()==2) {
        int f=ep[0]-'a', r=ep[1]-'1';
        if (f>=0&&f<8&&r>=0&&r<8) ep_sq = r*8+f;
    }
    halfmove=hm; fullmove=fm;
    hash=compute_hash();
    history.push_back(hash);
    return true;
}

std::string Board::get_fen() const {
    std::ostringstream os;
    for (int r=7;r>=0;--r) {
        int empty=0;
        for (int f=0;f<8;++f) {
            int s=r*8+f;
            if (is_empty(s)) { ++empty; continue; }
            if (empty) { os<<empty; empty=0; }
            Piece p=at(s);
            char c="pnbrqk"[type_of(p)];
            if (color_of(p)==WHITE) c=std::toupper(c);
            os<<c;
        }
        if (empty) os<<empty;
        if (r) os<<'/';
    }
    os<<(side==WHITE?" w ":" b ");
    if (!castling) os<<'-';
    else {
        if (castling&1) os<<'K'; if (castling&2) os<<'Q';
        if (castling&4) os<<'k'; if (castling&8) os<<'q';
    }
    os<<' ';
    if (ep_sq<0) os<<'-';
    else os<<char('a'+file_of(ep_sq))<<char('1'+rank_of(ep_sq));
    os<<' '<<halfmove<<' '<<fullmove;
    return os.str();
}

bool Board::is_attacked(int s, Color by) const {
    // pawns
    int dir = by==WHITE ? 1 : -1;
    for (int df : {-1,1}) {
        int from = s - dir*8 - df;
        if (on_board(from) && same_rank(from, s-dir*8) && at(from)==make_piece(by,PAWN)) return true;
    }
    // knights
    for (int d : knight_d) {
        int from=s+d;
        if (on_board(from) && abs(file_of(from)-file_of(s))<=2 && at(from)==make_piece(by,KNIGHT)) return true;
    }
    // king
    for (int d : king_d) {
        int from=s+d;
        if (on_board(from) && abs(file_of(from)-file_of(s))<=1 && at(from)==make_piece(by,KING)) return true;
    }
    // sliding
    auto slide=[&](const int* dirs, int n, PieceType t1, PieceType t2) {
        for (int i=0;i<n;++i) {
            int d=dirs[i], from=s+d;
            while (on_board(from) && abs(file_of(from)-file_of(from-d))<=1) {
                Piece p=at(from);
                if (p!=EMPTY) {
                    if (color_of(p)==by && (type_of(p)==t1 || type_of(p)==t2)) return true;
                    break;
                }
                from+=d;
            }
        }
        return false;
    };
    if (slide(bishop_d,4,BISHOP,QUEEN)) return true;
    if (slide(rook_d,4,ROOK,QUEEN)) return true;
    return false;
}

bool Board::in_check(Color c) const {
    int ks=-1;
    for (int i=0;i<64;++i) if (at(i)==make_piece(c,KING)) { ks=i; break; }
    if (ks<0) return false;
    return is_attacked(ks, c==WHITE?BLACK:WHITE);
}

std::vector<Move> Board::gen_moves(bool legal_only) const {
    std::vector<Move> moves;
    auto add=[&](int f, int t, PieceType promo=NO_PIECE, bool ep=false, bool castle=false) {
        Move m; m.from=f; m.to=t; m.promo=promo; m.is_ep=ep; m.is_castle=castle;
        moves.push_back(m);
    };
    int pawn_dir = side==WHITE ? 8 : -8;
    int start_rank = side==WHITE ? 1 : 6;
    int promo_rank = side==WHITE ? 7 : 0;

    for (int s=0;s<64;++s) {
        Piece p=at(s);
        if (p==EMPTY || color_of(p)!=side) continue;
        PieceType t=type_of(p);

        if (t==PAWN) {
            int to=s+pawn_dir;
            if (on_board(to) && is_empty(to)) {
                if (rank_of(to)==promo_rank) {
                    for (PieceType pr : {QUEEN,ROOK,BISHOP,KNIGHT}) add(s,to,pr);
                } else add(s,to);
                if (rank_of(s)==start_rank) {
                    int to2=s+2*pawn_dir;
                    if (is_empty(to2)) add(s,to2);
                }
            }
            for (int df : {-1,1}) {
                int cap=s+pawn_dir+df;
                if (!on_board(cap) || abs(file_of(cap)-file_of(s))!=1) continue;
                if (!is_empty(cap) && color_of(at(cap))==opponent()) {
                    if (rank_of(cap)==promo_rank) {
                        for (PieceType pr : {QUEEN,ROOK,BISHOP,KNIGHT}) add(s,cap,pr);
                    } else add(s,cap);
                } else if (cap==ep_sq && is_empty(cap) && rank_of(cap)==(side==WHITE?5:2) && at(cap+(side==WHITE?-8:8))==make_piece(opponent(),PAWN)) add(s,cap,NO_PIECE,true);
            }
        } else if (t==KNIGHT) {
            for (int d : knight_d) {
                int to=s+d;
                if (!on_board(to) || abs(file_of(to)-file_of(s))>2) continue;
                if (is_empty(to) || color_of(at(to))==opponent()) add(s,to);
            }
        } else if (t==KING) {
            for (int d : king_d) {
                int to=s+d;
                if (!on_board(to) || abs(file_of(to)-file_of(s))>1) continue;
                if (is_empty(to) || color_of(at(to))==opponent()) add(s,to);
            }
            // castling
            if (side==WHITE && s==4) {
                if ((castling&1) && at(7)==W_ROOK && is_empty(5)&&is_empty(6) && !is_attacked(4,BLACK)&&!is_attacked(5,BLACK)&&!is_attacked(6,BLACK))
                    add(4,6,NO_PIECE,false,true);
                if ((castling&2) && at(0)==W_ROOK && is_empty(3)&&is_empty(2)&&is_empty(1) && !is_attacked(4,BLACK)&&!is_attacked(3,BLACK)&&!is_attacked(2,BLACK))
                    add(4,2,NO_PIECE,false,true);
            } else if (side==BLACK && s==60) {
                if ((castling&4) && at(63)==B_ROOK && is_empty(61)&&is_empty(62) && !is_attacked(60,WHITE)&&!is_attacked(61,WHITE)&&!is_attacked(62,WHITE))
                    add(60,62,NO_PIECE,false,true);
                if ((castling&8) && at(56)==B_ROOK && is_empty(59)&&is_empty(58)&&is_empty(57) && !is_attacked(60,WHITE)&&!is_attacked(59,WHITE)&&!is_attacked(58,WHITE))
                    add(60,58,NO_PIECE,false,true);
            }
        } else {
            const int* dirs = (t==BISHOP||t==QUEEN) ? bishop_d : nullptr;
            int nd = (t==BISHOP) ? 4 : (t==ROOK) ? 4 : 8;
            if (t==QUEEN) { /* both */ }
            auto slide=[&](const int* darr, int n) {
                for (int i=0;i<n;++i) {
                    int d=darr[i], to=s+d;
                    while (on_board(to) && abs(file_of(to)-file_of(to-d))<=1) {
                        if (is_empty(to)) { add(s,to); to+=d; continue; }
                        if (color_of(at(to))==opponent()) add(s,to);
                        break;
                    }
                }
            };
            if (t==BISHOP || t==QUEEN) slide(bishop_d,4);
            if (t==ROOK || t==QUEEN) slide(rook_d,4);
        }
    }

    if (!legal_only) return moves;
    std::vector<Move> legal;
    Board tmp=*this;
    Color us = side;
    for (auto& m : moves) {
        Piece cap = tmp.at(m.to);
        if (m.is_ep) cap = make_piece(opponent(),PAWN);
        uint8_t oc=tmp.castling; int8_t oep=tmp.ep_sq; int oh=tmp.halfmove; uint64_t ohsh=tmp.hash;
        tmp.make(m);
        if (!tmp.in_check(us)) legal.push_back(m);
        tmp.unmake(m,cap,oc,oep,oh,ohsh);
    }
    return legal;
}

void Board::make(const Move& m) {
    Piece moving = at(m.from);
    Piece captured = at(m.to);
    if (m.is_ep) {
        int cap_sq = m.to + (side==WHITE ? -8 : 8);
        captured = at(cap_sq);
        put(cap_sq, EMPTY);
    }
    put(m.to, m.promo!=NO_PIECE ? make_piece(side,m.promo) : moving);
    put(m.from, EMPTY);

    // castling rights
    if (type_of(moving)==KING) {
        if (side==WHITE) castling &= ~3;
        else castling &= ~12;
    }
    if (type_of(moving)==ROOK) {
        if (m.from==0) castling&=~2; if (m.from==7) castling&=~1;
        if (m.from==56) castling&=~8; if (m.from==63) castling&=~4;
    }
    if (type_of(captured)==ROOK) {
        if (m.to==0) castling&=~2; if (m.to==7) castling&=~1;
        if (m.to==56) castling&=~8; if (m.to==63) castling&=~4;
    }

    // castle rook move
    if (m.is_castle) {
        if (m.to==6) { put(5,at(7)); put(7,EMPTY); }
        else if (m.to==2) { put(3,at(0)); put(0,EMPTY); }
        else if (m.to==62) { put(61,at(63)); put(63,EMPTY); }
        else if (m.to==58) { put(59,at(56)); put(56,EMPTY); }
    }

    // ep
    int8_t new_ep=-1;
    if (type_of(moving)==PAWN && abs((int)m.to-(int)m.from)==16)
        new_ep = (m.from+m.to)/2;
    ep_sq = new_ep;

    if (type_of(moving)==PAWN || captured!=EMPTY) halfmove=0;
    else ++halfmove;
    if (side==BLACK) ++fullmove;
    side = opponent();
    hash = compute_hash();
    history.push_back(hash);
}

void Board::unmake(const Move& m, Piece cap, uint8_t old_castling, int8_t old_ep, int old_half, uint64_t old_hash) {
    side = opponent();
    if (side==BLACK) --fullmove;
    halfmove=old_half;
    castling=old_castling;
    ep_sq=old_ep;
    hash=old_hash;
    if (!history.empty()) history.pop_back();

    Piece moving = at(m.to);
    if (m.promo!=NO_PIECE) moving = make_piece(side,PAWN);
    put(m.from, moving);
    put(m.to, EMPTY);

    if (m.is_ep) {
        int cap_sq = m.to + (side==WHITE ? -8 : 8);
        put(cap_sq, make_piece(opponent(),PAWN));
    } else if (cap!=EMPTY) {
        put(m.to, cap);
    }

    if (m.is_castle) {
        if (m.to==6) { put(7,at(5)); put(5,EMPTY); }
        else if (m.to==2) { put(0,at(3)); put(3,EMPTY); }
        else if (m.to==62) { put(63,at(61)); put(61,EMPTY); }
        else if (m.to==58) { put(56,at(59)); put(59,EMPTY); }
    }
}

bool Board::is_checkmate() const {
    if (!in_check(side)) return false;
    return gen_moves(true).empty();
}

bool Board::is_stalemate() const {
    if (in_check(side)) return false;
    return gen_moves(true).empty();
}

bool Board::is_draw_repetition() const {
    if (history.size()<4) return false;
    uint64_t h=history.back();
    int cnt=0;
    for (auto x : history) if (x==h) ++cnt;
    return cnt>=3;
}

bool Board::is_game_over() const {
    return is_checkmate() || is_stalemate() || is_draw_50() || is_draw_repetition();
}

uint64_t Board::compute_hash() const {
    uint64_t h=0;
    for (int i=0;i<64;++i) {
        if (sq[i]!=EMPTY) {
            uint64_t key=(uint64_t(sq[i])*64+i+1)*0x9e3779b97f4a7c15ULL;
            key=(key^(key>>30))*0xbf58476d1ce4e5b9ULL;
            key=(key^(key>>27))*0x94d049bb133111ebULL;
            h^=key^(key>>31);
        }
    }
    h ^= uint64_t(side)*0x123456789ULL;
    h ^= uint64_t(castling)*0xABCDEFULL;
    // The en passant right matters for repetition only if a legal capture exists.
    if(ep_sq>=0 && rank_of(ep_sq)==(side==WHITE?5:2) && is_empty(ep_sq)){
        int victim=ep_sq+(side==WHITE?-8:8);
        if(at(victim)==make_piece(opponent(),PAWN)) for(int from:{victim-1,victim+1}){
            if(!same_rank(from,victim) || at(from)!=make_piece(side,PAWN)) continue;
            Board test=*this;
            test.put(from,EMPTY);test.put(victim,EMPTY);test.put(ep_sq,at(from));
            if(!test.in_check(side)){h ^= uint64_t(ep_sq+1)*0x11111111ULL;break;}
        }
    }
    return h;
}

uint64_t perft(Board& b, int depth) {
    if (depth==0) return 1;
    auto moves=b.gen_moves(true);
    if (depth==1) return moves.size();
    uint64_t nodes=0;
    for (auto& m : moves) {
        Piece cap=b.at(m.to);
        if (m.is_ep) cap=make_piece(b.opponent(),PAWN);
        uint8_t oc=b.castling; int8_t oep=b.ep_sq; int oh=b.halfmove; uint64_t ohsh=b.hash;
        b.make(m);
        nodes += perft(b, depth-1);
        b.unmake(m,cap,oc,oep,oh,ohsh);
    }
    return nodes;
}

const char* core_version() { return "0.13.0-step13"; }

void Clock::start(const TimeControl& tc, uint64_t now_ms) {
    white_ms = tc.base_ms;
    black_ms = tc.base_ms;
    inc_ms = tc.inc_ms;
    running = WHITE;
    flagged = false;
    flag_side = NO_COLOR;
    last_tick_ms = now_ms;
}

void Clock::on_move(Color who_moved, uint64_t now_ms) {
    if (flagged) return;
    tick(now_ms);
    if (flagged) return;
    if (who_moved == WHITE) white_ms += inc_ms;
    else black_ms += inc_ms;
    running = (who_moved == WHITE) ? BLACK : WHITE;
    last_tick_ms = now_ms;
}

void Clock::tick(uint64_t now_ms) {
    if (flagged) { last_tick_ms = now_ms; return; }
    int64_t delta = (int64_t)now_ms - (int64_t)last_tick_ms;
    if (delta <= 0) return;
    if (running == WHITE) {
        white_ms -= (int)delta;
        if (white_ms <= 0) { white_ms = 0; flagged = true; flag_side = WHITE; }
    } else {
        black_ms -= (int)delta;
        if (black_ms <= 0) { black_ms = 0; flagged = true; flag_side = BLACK; }
    }
    last_tick_ms = now_ms;
}

}
