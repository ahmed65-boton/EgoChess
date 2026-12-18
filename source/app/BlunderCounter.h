#pragma once
namespace egochess {
// Count each *evaluated* human move at most once, not each engine info line.
struct BlunderCounter {
    static constexpr int limit=6, threshold_cp=180;
    int count=0, last_ply=-1;
    void reset(){count=0;last_ply=-1;}
    bool observe(int ply,int loss_cp){
        if(ply<=last_ply)return false;
        last_ply=ply;
        if(loss_cp<threshold_cp || count>=limit)return false;
        ++count;
        return count==limit;
    }
};
}
