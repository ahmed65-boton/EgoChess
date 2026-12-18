#pragma once
#include "platform.h"
#include "core.h"
namespace egochess {
// Original geometric "Ivory & Slate" chess set. The units are logical
// coordinates; SDL draws the geometry at the native framebuffer size.
inline void draw_piece_art(Platform& p,int x,int y,Piece piece) {
    if(piece==EMPTY)return;
    const bool white=color_of(piece)==WHITE;
    if(p.draw_piece_sprite(x,y,white,int(type_of(piece))))return;
    const unsigned edge=white?0x314239:0x111c23, fill=white?0xfaf4df:0x263746,
        highlight=white?0xd9cdb2:0x7792a0;
    // A dark outline pass, then a slightly smaller silhouette on top.
    auto silhouette=[&](float x0,float y0,float s,unsigned col) {
        auto poly=[&](std::initializer_list<std::pair<float,float>> pts){p.polygon(x0,y0,s,col,pts);};
        auto oval=[&](float cx,float cy,float rx,float ry){p.ellipse(x0+cx*s,y0+cy*s,rx*s,ry*s,col);};
        poly({{9,48},{39,48},{43,53},{43,57},{5,57},{5,53}});
        poly({{14,41},{34,41},{38,49},{10,49}});
        switch(type_of(piece)){
        case PAWN:
            poly({{20,20},{28,20},{32,43},{16,43}});
            oval(24,15,9,9);
            break;
        case KNIGHT:
            poly({{15,42},{19,25},{34,20},{35,42}});
            poly({{11,27},{14,14},{28,6},{39,19},{34,30},{19,28}});
            poly({{25,9},{29,1},{35,13},{25,18}});
            break;
        case BISHOP:
            poly({{20,22},{28,22},{33,43},{15,43}});
            poly({{24,5},{35,20},{32,29},{16,29},{13,20}});
            oval(24,5,3,3);
            break;
        case ROOK:
            poly({{16,19},{32,19},{35,43},{13,43}});
            poly({{10,10},{38,10},{36,22},{12,22}});
            for(int a: {10,21,32})poly({{float(a),4},{float(a+6),4},{float(a+6),13},{float(a),13}});
            break;
        case QUEEN:
            poly({{15,21},{33,21},{29,33},{19,33}});
            poly({{19,31},{29,31},{34,43},{14,43}});
            poly({{8,10},{24,18},{24,26},{14,26}});
            poly({{24,18},{40,10},{34,26},{24,26}});
            poly({{18,16},{24,4},{30,16},{24,22}});
            oval(8,9,3.5f,3.5f);oval(24,4,3.5f,3.5f);oval(40,9,3.5f,3.5f);
            break;
        case KING:
            poly({{15,22},{33,22},{29,33},{19,33}});
            poly({{19,31},{29,31},{34,43},{14,43}});
            oval(17,22,9,8);oval(31,22,9,8);
            poly({{21,1},{27,1},{27,17},{21,17}});
            poly({{16,5},{32,5},{32,11},{16,11}});
            break;
        default:break;
        }
    };
    silhouette(float(x+8),float(y+3),1.f,edge);
    silhouette(float(x+10),float(y+5),0.9167f,fill);
    // Engraved accents, unique to this set.
    p.line(x+20,y+49,x+44,y+49,highlight);
    switch(type_of(piece)){
        case KNIGHT:p.ellipse(float(x+35),float(y+16),1.8f,1.8f,white?edge:highlight);break;
        case BISHOP:p.line(x+30,y+14,x+35,y+22,white?edge:highlight);break;
        case ROOK:p.line(x+22,y+26,x+42,y+26,highlight);break;
        case KING:case QUEEN:p.line(x+22,y+32,x+42,y+32,highlight);break;
        default:break;
    }
}
}
