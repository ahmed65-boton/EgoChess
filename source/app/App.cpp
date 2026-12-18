#include "App.h"
#include "Pieces.h"
#include "EgoChat.h"
#include <cmath>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <cstdint>
#include <cstdlib>
namespace fs=std::filesystem;
namespace egochess {
using std::string;
using std::to_string;
constexpr unsigned mint=0x8fd7b6, paper=0xf2f4f2, muted=0xa7b4bb, card=0x1b242b, ink=0x11191f;
constexpr unsigned line_color=0x34434b, danger=0xf46c76, bg=0x10171c;
uint64_t App::now_ms() const {return SDL_GetTicks();}
bool App::init(){
    settings_.load(Settings::default_path());
    if(!plat_.init("EgoChess",settings_.window_w,settings_.window_h)) return false;
    plat_.set_sound_enabled(settings_.sound_enabled);
    plat_.set_volume(settings_.volume);
    const char* base=SDL_GetBasePath();
    string dir=base?base:"./";
    engine_path_=dir+"stockfish.exe";
    // The live chat uses original, short move-aware lines instead of database IDs.
    storage_.init(default_storage_root());
    profile_dir_=fs::u8path(storage_.root())/"profile";
    if(profile_.load(profile_dir_)){
        load_profile_photo(profile_);
        start_new_game();
    }else open_profile(true);
    return true;
}
void App::configure_engine(){
    if(!vs_engine_) return;
    if(!engine_.start(engine_path_)){
        vs_engine_=false;
        notice_=evil_name()+" unavailable. Local play enabled.";
        return;
    }
    OpponentConfig cfg;
    cfg.target_elo=game_engine_elo_;
    cfg.movetime_ms=std::clamp(settings_.engine_movetime_ms,50,10000);
    engine_.set_option("Threads","1");
    opponent_.configure(cfg);
    opponent_.new_game();
}
void App::start_new_game(){
    net_.close(); hello_sent_=false; online_game_=false;
    reset_game(false);
}
void App::reset_game(bool online){
    stop_eval();
    blunders_.reset();punishment_=false;laser_preview_=false;punish_square_=-1;
    online_game_=online;
    analyzer_.stop();
    engine_.stop();
    panel_=Panel::Play;
    board_=Board{};
    rating_at_start_=rating_.elo;
    result_=GameResult::Active;
    notice_.clear(); end_msg_.clear(); last_comment_.clear();
    hist_.clear(); uci_moves_.clear();
    engine_thinking_=offer_=resign_=animating_=false;
    next_offer_=0;
    sel_sq_=promotion_=-1;
    legal_=board_.gen_moves();
    vs_engine_=!online && settings_.vs_engine_default;
    game_engine_elo_=settings_.engine_elo==0?Opponent::calibrate_engine_elo(rating_.elo):std::clamp(settings_.engine_elo,1320,3190);
    if(!online) {
        configure_engine();
        tc_=settings_.time_control();
        clock_.start(tc_,now_ms());
        eval_ok_=live_eval_engine_.start(engine_path_);
        if(eval_ok_) {
            live_eval_engine_.set_option("Threads","1");
            live_eval_engine_.set_option("Hash","16");
            live_eval_engine_.set_option("UCI_LimitStrength","false");
            queue_eval();
        }
    } else {
        tc_={0,0,"Untimed"};
        last_comment_="Connected. This match is unrated and has no engine assistance.";
    }
}
void App::run(){
    while(true){
        plat_.set_wide_layout(!profile_open_ && !punishment_ && !laser_preview_);
        if(!plat_.pump_events())break;
        if(punishment_){
            if(now_ms()-punish_start_>=2400)std::_Exit(EXIT_SUCCESS); // No post-destruction screen.
            draw_punishment();plat_.present();SDL_Delay(16);continue;
        }
        if(laser_preview_){
            if(now_ms()-punish_start_>=2550 || plat_.key_escape()){
                laser_preview_=false;
                punish_square_=-1;
                clock_.last_tick_ms=now_ms(); // preview time never charged to either player
                notice_="Laser test complete. No changes to the game.";
            }else{
                draw_punishment();plat_.present();SDL_Delay(16);continue;
            }
            // Consume this frame (including Esc/click), return to Settings.
            plat_.clear(16,23,28);draw_board();box(576,16,428,558,card);
            plat_.text(596,260,"Returning to settings...",20,paper,388);
            plat_.present();SDL_Delay(16);continue;
        }
        if(profile_open_){
            draw_profile();plat_.present();SDL_Delay(16);continue;
        }
        poll_online();
        if(!online_game_ && panel_!=Panel::Review) poll_eval();
        if(punishment_)continue;
        if(!online_game_ && panel_!=Panel::Review && result_==GameResult::Active){
            if(uci_moves_.empty() || (vs_engine_ && position_eval_pending())) clock_.last_tick_ms=now_ms();
            clock_.tick(now_ms());
            if(clock_.is_flagged()){
                bool white=clock_.flag_side==WHITE;
                finish(white?GameResult::Black:GameResult::White,white?"Black wins on time":"White wins on time");
            }else poll_engine();
        }
        update_anim();
        if(plat_.key_escape()){
            if(panel_==Panel::Review) leave_review();
            else if(panel_==Panel::Online){net_.close();hello_sent_=false;panel_=Panel::Play;}
            else if(panel_!=Panel::Play) panel_=Panel::Play;
            else {sel_sq_=promotion_=-1; resign_=offer_=false;}
        }
        if(!online_game_ && panel_!=Panel::Online && !plat_.dropped.empty() && !engine_thinking_) open_file(plat_.dropped);
        draw();
        plat_.present();
        SDL_Delay(animating_?16:33); // Lower idle rendering cost on CPU-only machines.
    }
}
void App::shutdown(){
    if(profile_open_)discard_draft_photo();
    net_.close();
    stop_eval();
    analyzer_.stop();
    engine_.stop();
    settings_.save(Settings::default_path());
    plat_.shutdown();
}
void App::poll_engine(){
    if(!vs_engine_ || board_.side!=BLACK || position_eval_pending()) return;
    if(!engine_thinking_){
        opponent_.set_position_fen(board_.get_fen());
        opponent_.request_move();
        deadline_=now_ms()+opponent_.config().movetime_ms+5000;
        engine_thinking_=true;
    }
    auto info=engine_.latest();
    if(info.bestmove.empty() && engine_.is_running() && now_ms()<deadline_) return;
    engine_thinking_=false;
    Move m;
    if(!apply_uci(board_,info.bestmove,m)){
        engine_.stop();
        vs_engine_=false;
        notice_="Engine stopped. Local play enabled.";
        return;
    }
    int score=info.mate?(info.mate_in>0?10000:-10000):info.score_cp;
    opponent_.observe_eval(score,int(uci_moves_.size()),false);
    if(opponent_.wants_resign()) finish(GameResult::White,"Black resigns");
    else{
        play(m);
        if(result_==GameResult::Active && opponent_.wants_draw_offer() && int(hist_.size())>=next_offer_){
            offer_=true;
            next_offer_=int(hist_.size())+10;
        }
    }
    opponent_.clear_offers();
}
void App::handle_click(int sq){
    if(!local_turn()) return;
    if(color_of(board_.at(sq))==board_.side){
        sel_sq_=sel_sq_==sq?-1:sq;
        return;
    }
    for(auto m:legal_) if(m.from==sel_sq_ && m.to==sq){
        if(m.promo!=NO_PIECE) promotion_=sq;
        else play(m);
        return;
    }
    sel_sq_=-1;
}
void App::play(Move m,bool remote){
    if(online_game_ && !remote) {
        if(!local_turn())return;
        if(!net_.send_line("MOVE "+to_string(uci_moves_.size()+1)+" "+move_to_uci(m))) {
            finish(GameResult::Aborted,"Connection lost");return;
        }
    }
    Board before=board_;
    if(!online_game_){
        clock_.on_move(board_.side,now_ms());
        if(clock_.flagged) return;
    }
    notice_.clear();
    hist_.push_back(move_to_san(board_,m));
    uci_moves_.push_back(move_to_uci(m));
    board_.make(m);
    sel_sq_=promotion_=-1;
    play_move_sfx(before,m);
    begin_anim(m.from,m.to);
    if(!online_game_) comment_on_move(before,m);
    legal_=board_.gen_moves();
    if(legal_.empty()){
        if(!board_.in_check(board_.side)) finish(GameResult::Draw,"Stalemate");
        else if(board_.side==BLACK) finish(GameResult::White,"White wins by checkmate");
        else finish(GameResult::Black,"Black wins by checkmate");
    }else if(board_.is_draw_50()) finish(GameResult::Draw,"Draw by 50-move rule");
    else if(board_.is_draw_repetition()) finish(GameResult::Draw,"Draw by repetition");
}
SavedGame App::snapshot(){
    string res=result_==GameResult::White?"1-0":result_==GameResult::Black?"0-1":result_==GameResult::Draw?"1/2-1/2":"*";
    return Storage::make_game(tc_.name,uci_moves_,res,vs_engine_,false,rating_at_start_,rating_.elo,online_game_?"Online White":"White",online_game_?"Online Black":vs_engine_?evil_name():"Black");
}
void App::finish(GameResult r,string message){
    if(result_!=GameResult::Active) return;
    result_=r;
    if(engine_thinking_) engine_.stop();
    offer_=resign_=engine_thinking_=false;
    sel_sq_=promotion_=-1;
    end_msg_=message;
    if(online_game_) {
        if(r!=GameResult::Aborted) storage_.auto_save_recent(snapshot());
        plat_.play_game_end_sound();
        return;
    }
    int opponent=vs_engine_?opponent_.config().target_elo:2000;
    if(r==GameResult::White) rating_.apply_win(opponent);
    else if(r==GameResult::Black) rating_.apply_loss(opponent);
    else rating_.apply_draw(opponent);
    if(r!=GameResult::Aborted) storage_.auto_save_recent(snapshot());
    if(panel_==Panel::Saves) refresh_slots();
    plat_.play_game_end_sound();
}
void App::comment_on_move(const Board& before,const Move& m){
    const bool queen=before.at(m.to)!=EMPTY && type_of(before.at(m.to))==QUEEN;
    const bool mate=board_.is_checkmate();
    queue_eval(queen);
    if(!vs_engine_ || before.side==WHITE){
        last_comment_=ego_chat(0,queen,mate,true,uci_moves_.size());
    } else if(mate) {
        last_comment_=ego_chat(0,false,true,false,uci_moves_.size());
    } else if(queen) {
        last_comment_="Your queen just clocked out. Hope you had a backup plan.";
    }
}
void App::stop_eval(){
    live_eval_engine_.stop();
    eval_jobs_.clear();
    eval_busy_=eval_ok_=eval_known_=eval_mate_=false;
    eval_ply_=previous_ply_=-1;
    eval_cp_=previous_cp_=eval_mate_in_=0;
}
void App::queue_eval(bool queen){
    if(!eval_ok_ || online_game_)return;
    // Keep at most one running job and a few queued positions. No stale
    // scores are ever attributed to the wrong ply.
    EvalJob job{board_.get_fen(),int(uci_moves_.size()),board_.side,queen};
    if(eval_jobs_.size()>=5) {
        if(eval_busy_)eval_jobs_.erase(eval_jobs_.begin()+1,eval_jobs_.end());
        else eval_jobs_.clear();
    }
    eval_jobs_.push_back(std::move(job));
}
void App::poll_eval(){
    if(!eval_ok_)return;
    if(!live_eval_engine_.is_running() || (eval_busy_ && now_ms()>eval_deadline_ && live_eval_engine_.latest().bestmove.empty())) {
        stop_eval();return;
    }
    if(eval_busy_){
        const auto info=live_eval_engine_.latest();
        const auto& job=eval_jobs_.front();
        int sign=job.side==WHITE?1:-1;
        int mate_value=info.mate_in>0?10000:-10000;
        int cp=sign*(info.mate?mate_value:std::clamp(info.score_cp,-9999,9999));
        if(info.depth>0 && job.ply==int(uci_moves_.size())){
            eval_cp_=cp;eval_mate_=info.mate;
            eval_mate_in_=sign*info.mate_in;eval_known_=true;eval_ply_=job.ply;
        }
        if(!info.bestmove.empty()){
            bool trigger=false;
            if(info.depth>0){
                const bool paired=job.ply>0 && previous_ply_==job.ply-1;
                if(paired && (!vs_engine_ || job.side==BLACK) && result_==GameResult::Active){
                    int loss=sign*(cp-previous_cp_);
                    if(job.ply==int(uci_moves_.size()))last_comment_=ego_chat(loss,job.queen,false,false,job.ply);
                    // Only human White's moves count in an offline bot match.
                    if(vs_engine_ && !online_game_ && job.side==BLACK && job.ply==int(uci_moves_.size())){
                        trigger=blunders_.observe(job.ply,loss);
                    }
                }
                previous_cp_=cp;previous_ply_=job.ply;
            }else if(vs_engine_){
                // A failed evaluation cannot ever freeze play or count a blunder.
                stop_eval();return;
            }
            eval_jobs_.pop_front();eval_busy_=false;
            if(trigger){start_punishment();return;}
        }
    }
    if(!eval_busy_ && !eval_jobs_.empty()){
        live_eval_engine_.set_position(eval_jobs_.front().fen);
        live_eval_engine_.go_movetime(220);
        eval_busy_=true;eval_deadline_=now_ms()+4000;
    }
}
bool App::position_eval_pending() const{
    return eval_ok_ && (eval_busy_ || !eval_jobs_.empty()) && previous_ply_!=int(uci_moves_.size());
}
bool App::local_turn() const{
    if(online_game_)return result_==GameResult::Active && net_.state()==Online::State::Connected && board_.side==local_color_;
    return !vs_engine_ || (board_.side==WHITE && !position_eval_pending());
}
void App::close_online(){
    net_.close();hello_sent_=false;
    if(online_game_ && result_==GameResult::Active)finish(GameResult::Aborted,"Match disconnected");
    panel_=Panel::Play;
}
void App::poll_online(){
    if(net_.state()==Online::State::Idle)return;
    net_.poll();
    if(net_.state()==Online::State::Connected && !hello_sent_){
        hello_sent_=net_.send_line("HELLO EGOCHESS/2");
        connection_deadline_=now_ms()+10000;
    }
    for(const auto& msg:net_.take()){
        if(panel_==Panel::Online && msg=="HELLO EGOCHESS/2"){
            local_color_=net_.is_host()?WHITE:BLACK;
            reset_game(true);
            net_notice_.clear();
            continue;
        }
        if(!online_game_ || result_!=GameResult::Active){
            if(panel_==Panel::Online){net_.close();net_notice_="Incompatible or invalid peer";hello_sent_=false;}
            continue;
        }
        if(msg=="RESIGN"){
            finish(local_color_==WHITE?GameResult::White:GameResult::Black,"Opponent resigned");
            continue;
        }
        std::string expected="MOVE "+to_string(uci_moves_.size()+1)+" ";
        Move m;
        const auto uci=msg.starts_with(expected)?msg.substr(expected.size()):string{};
        bool valid_chars=uci.find_first_not_of("abcdefgh12345678qrbn")==string::npos;
        if(valid_chars && board_.side!=local_color_ && apply_uci(board_,uci,m)){
            play(m,true);
        } else {
            net_.close();finish(GameResult::Aborted,"Invalid peer move. Match ended.");
            break;
        }
    }
    if(net_.state()==Online::State::Failed){
        net_notice_=net_.error();
        if(online_game_ && result_==GameResult::Active)finish(GameResult::Aborted,"Opponent disconnected");
        net_.close();hello_sent_=false;
    }
    if(panel_==Panel::Online &&
       (net_.state()==Online::State::Connecting || net_.state()==Online::State::Connected) &&
       now_ms()>connection_deadline_){
        net_.close();hello_sent_=false;net_notice_="Connection or handshake timed out";
    }
}
void App::draw_online(){
    plat_.text(596,36,"Play with a friend",26,paper);
    plat_.text(596,83,"DIRECT ONLINE MATCH",14,mint);
    plat_.text(596,108,"Private LAN or VPN / IPv4 / unrated",16,muted,388);
    auto state=net_.state();
    if(state==Online::State::Idle){
        if(button(596,147,388,44,"Host match as White",true)){
            hello_sent_=false;net_notice_.clear();net_.host();
        }
        plat_.text(596,209,"JOIN AS BLACK",14,muted);
        if(plat_.key_pressed(SDLK_BACKSPACE) && !peer_ip_.empty())peer_ip_.pop_back();
        for(int d=0;d<10;++d)if(plat_.key_pressed(SDLK_0+d) && peer_ip_.size()<15) peer_ip_+=char('0'+d);
        if(plat_.key_pressed(SDLK_PERIOD) && peer_ip_.size()<15)peer_ip_+='.';
        plat_.rounded_rect(596,239,278,42,7,ink);
        plat_.text(606,252,peer_ip_.empty()?"Type host IPv4 address":peer_ip_,16,paper,258);
        if(button(882,239,102,42,"Paste IP"))peer_ip_=plat_.clipboard();
        if(button(596,293,388,42,"Join match",true) || plat_.key_pressed(SDLK_RETURN)){
            hello_sent_=false;net_notice_.clear();net_.join(peer_ip_);connection_deadline_=now_ms()+15000;
        }
        plat_.text(596,363,"Host: share your LAN or VPN IPv4.",16,muted);
        plat_.text(596,388,"Find it with ipconfig on Windows.",16,muted);
        plat_.text(596,415,"TCP 29888 / no public matchmaking",14,muted);
    }else{
        plat_.text(596,176,state==Online::State::Listening?"Waiting for a friend...":"Connecting to peer...",20,mint,388);
        plat_.text(596,221,"Share your private IPv4 with your friend.",16,paper,388);
        plat_.text(596,247,"Use the same EgoChess version.",16,muted,388);
        if(button(596,301,388,42,"Cancel")){
            net_.close();hello_sent_=false;net_notice_.clear();
        }
    }
    if(!net_notice_.empty())plat_.text(596,461,net_notice_,16,0xf2b478,388);
    if(button(596,510,388,40,"Back")){
        net_.close();hello_sent_=false;panel_=Panel::Play;
    }
}
void App::begin_anim(int from, int to) {
    if (!settings_.animations_enabled) return;
    animating_ = true;
    anim_from_ = from;
    anim_to_ = to;
    anim_t_ = 0.f;
    anim_start_ms_ = now_ms();
}

void App::update_anim() {
    if (!animating_) return;
    uint64_t elapsed = now_ms() - anim_start_ms_;
    anim_t_ = (float)elapsed / (float)ANIM_MS;
    if (anim_t_ >= 1.f) {
        anim_t_ = 1.f;
        animating_ = false;
    }
}

void App::play_move_sfx(const Board& before, const Move& m) {
    bool capture = !before.is_empty(m.to) || m.is_ep;
    if (capture) plat_.play_capture_sound();
    else plat_.play_move_sound();
    Board tmp = before;
    tmp.make(m);
    if (tmp.in_check(tmp.side)) plat_.play_check_sound();
}

void App::box(int x,int y,int w,int h,unsigned c){
    plat_.fill_rect(x,y,w,h,c>>16,(c>>8)&255,c&255);
}
static std::string utf8_path(const fs::path& path){
    auto u8=path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()),u8.size());
}
void App::load_profile_photo(EvilProfile& p){
    plat_.clear_avatar();
    if(p.image.empty())return;
    if(!plat_.load_avatar(utf8_path(profile_dir_/p.image))) {
        p.image.clear();p.x1=.36f;p.y1=.43f;p.x2=.64f;p.y2=.43f;
    }
}
void App::open_profile(bool first){
    profile_open_=true;profile_first_=first;
    draft_=profile_;eye_step_=2;profile_notice_.clear();
    plat_.text_input(true);
}
void App::discard_draft_photo(){
    if(!draft_.image.empty()&&draft_.image!=profile_.image){
        std::error_code ec;fs::remove(profile_dir_/draft_.image,ec);
    }
}
void App::select_photo(const std::string& selected){
    if(selected.empty())return;
    std::error_code ec;fs::create_directories(profile_dir_,ec);
    if(ec){profile_notice_="Could not create the local profile folder.";return;}
    auto stamp=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::string name="avatar-"+std::to_string(stamp)+".bmp";
    auto dest=profile_dir_/name;
    if(!plat_.import_avatar(selected,utf8_path(dest))){
        fs::remove(dest,ec);
        profile_notice_="Image could not be opened. Try a PNG, JPEG or BMP.";return;
    }
    discard_draft_photo();
    draft_.image=name;
    draft_.x1=.36f;draft_.y1=.43f;draft_.x2=.64f;draft_.y2=.43f;
    eye_step_=0;profile_notice_="Click the center of the left eye in the preview.";
}
void App::close_profile(bool save){
    if(save){
        auto first=draft_.name.find_first_not_of(' ');
        if(first==std::string::npos){profile_notice_="Enter a username first.";return;}
        draft_.name=draft_.name.substr(first,draft_.name.find_last_not_of(' ')-first+1);
        if(!EvilProfile::valid_name(draft_.name)){profile_notice_="Enter a username (up to 48 UTF-8 bytes).";return;}
        if(!draft_.image.empty()&&eye_step_!=2){profile_notice_="Mark both laser origins before saving.";return;}
        if(!draft_.save(profile_dir_)){profile_notice_="Could not save your local profile.";return;}
        if(!profile_.image.empty()&&profile_.image!=draft_.image){
            std::error_code ec;fs::remove(profile_dir_/profile_.image,ec);
        }
        profile_=draft_;
    }else{
        if(profile_first_)return;
        discard_draft_photo();
        load_profile_photo(profile_);
    }
    bool first=profile_first_;
    profile_open_=profile_first_=false;
    plat_.text_input(false);
    if(first)start_new_game();
    else {clock_.last_tick_ms=now_ms();notice_=save?"Evil profile saved.":"Profile unchanged.";}
}
void App::draw_evil_avatar(const EvilProfile& p,int x,int y,int size){
    box(x,y,size,size,0x251d28);
    float s=float(size)/100;
    auto X=[&](float u){return float(x)+u*s;};
    auto Y=[&](float v){return float(y)+v*s;};
    if(p.image.empty()||!plat_.draw_avatar_photo(x,y,size)){
        // Original illustrated villain coach (not an existing bot asset).
        plat_.ellipse(X(50),Y(52),48*s,48*s,0x422538);
        plat_.polygon(X(0),Y(0),s,0x101923,{{7,100},{17,83},{39,74},{61,74},{83,83},{93,100}});
        plat_.polygon(X(0),Y(0),s,0x67334b,{{30,80},{50,95},{70,80},{57,75},{43,75}});
        plat_.ellipse(X(50),Y(49),27*s,35*s,0xb27b5e);
        plat_.ellipse(X(50),Y(49),24*s,31*s,0xe0ac85);
        plat_.polygon(X(0),Y(0),s,0x20242d,{{23,40},{23,20},{36,10},{61,8},{76,20},{80,38},{63,31},{45,25},{32,35}});
        plat_.ellipse(X(36),Y(43),11*s,9*s,0x855b50);
        plat_.ellipse(X(64),Y(43),11*s,9*s,0x855b50);
        plat_.polygon(X(0),Y(0),s,0x2b2429,{{24,34},{46,32},{46,36},{26,38}});
        plat_.polygon(X(0),Y(0),s,0x2b2429,{{54,32},{76,34},{74,38},{54,36}});
        plat_.ellipse(X(36),Y(43),7*s,5.3f*s,0xf4eadd);
        plat_.ellipse(X(64),Y(43),7*s,5.3f*s,0xf4eadd);
        plat_.ellipse(X(36),Y(43),2.5f*s,3*s,0x352628);
        plat_.ellipse(X(64),Y(43),2.5f*s,3*s,0x352628);
        plat_.polygon(X(0),Y(0),s,0xaf745c,{{48,46},{43,58},{55,58}});
        plat_.polygon(X(0),Y(0),s,0x542f35,{{37,65},{65,61},{58,71},{45,72}});
        plat_.polygon(X(0),Y(0),s,0xf7e6cd,{{40,65},{62,63},{57,67},{46,68}});
    }

}
void App::start_laser_preview(){
    if(punishment_ || laser_preview_ || online_game_ || panel_!=Panel::Settings)return;
    if(engine_thinking_ || position_eval_pending()){
        notice_="Wait for the engine to finish, then test the laser.";
        return;
    }
    int target=-1;
    for(int sq=0;sq<64;++sq)if(board_.at(sq)==make_piece(WHITE,KING)){target=sq;break;}
    if(target<0){notice_="No white king to target.";return;}
    // A rendering-only debug preview: no finish(), no engine change,
    // no board/history mutation, no rating/strike changes, no save or exit.
    punish_square_=target;
    punish_start_=now_ms();
    laser_preview_=true;
}
void App::start_punishment(){
    if(punishment_ || online_game_ || !vs_engine_ || result_!=GameResult::Active)return;
    for(int sq=0;sq<64;++sq)if(board_.at(sq)==make_piece(WHITE,KING)){punish_square_=sq;break;}
    if(punish_square_<0)return;
    // Finalize a valid result before the cinematic. The board's actual king,
    // history, and PGN remain valid; only the rendered king vanishes.
    finish(GameResult::Black,"Six blunders - Evil wins");
    net_.close();hello_sent_=false;panel_=Panel::Play;animating_=false;
    stop_eval();
    last_comment_="Six blunders. Your king is being deleted.";
    // Keep an optional last-game recovery PGN locally (no destructive file operations).
    try {
        std::error_code ec;fs::create_directories(profile_dir_,ec);
        auto tmp=profile_dir_/"last-punishment.tmp";
        {std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
         if(f){f<<snapshot().pgn;f.close();if(f)fs::rename(tmp,profile_dir_/"last-punishment.pgn",ec);}}
    } catch(...) {}
    // Complete all persistent writes and owned engine shutdowns BEFORE the cinematic.
    // The window will disappear at the end of the destruction, with no teardown delay.
    analyzer_.stop();
    engine_.stop();
    settings_.save(Settings::default_path());
    punishment_=true;punish_start_=now_ms();
}
void App::draw_beam(float x,float y,float tx,float ty,float width){
    float dx=tx-x,dy=ty-y,len=std::hypot(dx,dy);
    if(len<.5f)return;
    float nx=-dy/len,ny=dx/len;
    auto ribbon=[&](float w,unsigned color){
        plat_.polygon(0,0,1,color,{{x+nx*w,y+ny*w},{tx+nx*w,ty+ny*w},
                                 {tx-nx*w,ty-ny*w},{x-nx*w,y-ny*w}});
    };
    ribbon(width*1.7f,0x8d2432);ribbon(width,0xff263e);ribbon(width*.38f,0xffe6dd);
}
void App::draw_punishment(){
    const auto elapsed=now_ms()-punish_start_;
    plat_.clear(16,23,28);
    plat_.text(48,14,laser_preview_?"DEBUG / LASER TEST":"EGOCHESS / KING DELETION",26,0xff5968,512);
    draw_board();
    plat_.rounded_rect(576,16,428,558,12,0x33404a);
    plat_.rounded_rect(577,17,426,556,11,card);
    constexpr int ax=682,ay=110,as=216;
    plat_.text(596,42,"Evil "+profile_.name,26,0xff5868,388);
    draw_evil_avatar(profile_,ax,ay,as);
    plat_.text(596,345,laser_preview_?"VISUAL TEST ONLY":"6 / 6 BLUNDERS",26,0xff5667,388);
    plat_.text(596,390,elapsed<700?"Charging...":elapsed<1300?"Target acquired.":laser_preview_?"Impact simulated.":"King deleted.",20,paper,388);
    plat_.text(596,435,laser_preview_?"King unaffected. Esc to cancel.":"Your ego has been terminated.",16,muted,388);
    float tx=48+64*(punish_square_%8)+32.f,ty=56+64*(7-punish_square_/8)+32.f;
    if(elapsed>=700 && elapsed<1650){
        auto fire=[&](float u,float v){
            float x=ax+std::clamp(u,0.f,1.f)*as,y=ay+std::clamp(v,0.f,1.f)*as;
            float reach=std::clamp(float(elapsed-700)/270.f,0.f,1.f);
            draw_beam(x,y,x+(tx-x)*reach,y+(ty-y)*reach,1.0f);
            // No artificial eyes or extra shapes over the photo; only the beam.
        };
        fire(profile_.x1,profile_.y1);fire(profile_.x2,profile_.y2);
    }
    if(elapsed>=1150&&elapsed<2400){
        float t=float(elapsed-1150)/1250.f;
        for(int i=0;i<20;++i){
            float a=float(i)*6.2831853f/20.f+float(i%3)*.24f;
            float r=(9.f+float(i%4)*4.f)+t*(36.f+float(i%5)*14.f);
            float px=tx+std::cos(a)*r,py=ty+std::sin(a)*r;
            float size=std::max(1.f,4.5f*(1.f-t));
            plat_.ellipse(px,py,size,size,i%3==0?0xfff0d8:0xff4c4c);
        }
        if(t<.38f){plat_.ellipse(tx,ty,16.f*(1-t),16.f*(1-t),0xff7168);plat_.ellipse(tx,ty,6,6,0xffeee4);}
    }
}

void App::draw_profile(){
    plat_.clear(16,23,28);
    plat_.rounded_rect(150,50,724,540,14,line_color);
    plat_.rounded_rect(151,51,722,538,13,card);
    plat_.text(200,77,profile_first_?"Create your evil rival":"Edit your evil rival",26,paper,624);
    plat_.text(200,126,"USERNAME",14,muted);
    if(plat_.key_pressed(SDLK_BACKSPACE)&&!draft_.name.empty()){
        size_t i=draft_.name.size()-1;
        while(i>0&&(static_cast<unsigned char>(draft_.name[i])&0xc0)==0x80)--i;
        draft_.name.erase(i);
    }
    // SDL provides UTF-8 input. Append complete input events only.
    if(!plat_.typed.empty()&&draft_.name.size()+plat_.typed.size()<=48){
        bool safe=true;for(unsigned char c:plat_.typed)if(c<32||c==127)safe=false;
        if(safe)draft_.name+=plat_.typed;
    }
    plat_.rounded_rect(200,148,624,45,8,ink);
    plat_.text(210,161,draft_.name.empty()?"Type your username":draft_.name,20,draft_.name.empty()?muted:paper,604);
    constexpr int ax=208,ay=222,as=240;
    draw_evil_avatar(draft_,ax,ay,as);
    auto m=plat_.mouse();
    if(eye_step_<2 && !draft_.image.empty()){
        if(eye_step_==1){
            plat_.ellipse(ax+draft_.x1*as,ay+draft_.y1*as,4,4,0xff4c61);
        }
        if(m.down&&m.x>=ax&&m.x<ax+as&&m.y>=ay&&m.y<ay+as){
            float u=float(m.x-ax)/as,v=float(m.y-ay)/as;
            if(eye_step_==0){draft_.x1=u;draft_.y1=v;eye_step_=1;profile_notice_="Now click the center of the right eye.";}
            else if(std::hypot(u-draft_.x1,v-draft_.y1)<.035f)profile_notice_="Choose the other eye.";
            else{draft_.x2=u;draft_.y2=v;eye_step_=2;profile_notice_="Laser origins saved.";}
        }
    }
    plat_.text(478,224,"Evil "+(draft_.name.empty()?std::string("username"):draft_.name),26,0xff6e73,340);
    plat_.text(478,263,"Choose a photo from your PC",16,paper,340);
    if(button(478,293,340,39,"Upload image..."))select_photo(plat_.pick_photo());
    if(!draft_.image.empty()&&button(478,340,340,38,"Set laser origins")){eye_step_=0;profile_notice_="Click the left eye, then the right eye.";}
    if(button(478,387,340,38,"Use illustrated rival")){
        discard_draft_photo();draft_.image.clear();
        draft_.x1=.36f;draft_.y1=.43f;draft_.x2=.64f;draft_.y2=.43f;
        eye_step_=2;plat_.clear_avatar();profile_notice_="Using the illustrated rival.";
    }
    plat_.text(478,443,"Photo stays on this PC",14,muted,340);
    if(!plat_.dropped.empty())select_photo(plat_.dropped);
    if(!profile_notice_.empty())plat_.text(200,484,profile_notice_,16,0xf5bd94,624);
    bool cancel=!profile_first_&&button(200,530,300,40,"Cancel");
    bool save=button(524,530,300,40,profile_first_?"Start playing":"Save profile",true);
    if(cancel||(!profile_first_&&plat_.key_escape()))close_profile(false);
    else if(save||plat_.key_pressed(SDLK_RETURN))close_profile(true);
}

bool App::button(int x,int y,int w,int h,const string& label,bool active){
    auto m=plat_.mouse();
    bool hot=m.x>=x && m.x<x+w && m.y>=y && m.y<y+h;
    // Flat, compact native controls: no double bevel, no faux 3-D.
    const bool pressed=hot&&m.down;
    const unsigned border=active?0x6dbd9b:(hot?0x66818a:line_color);
    const unsigned fill=active?(pressed?0x6fba99:hot?0xb0e7ce:mint)
                              :(pressed?0x172229:hot?0x2d3d45:0x222e36);
    plat_.rounded_rect(x,y,w,h,7,border);
    plat_.rounded_rect(x+1,y+1,w-2,h-2,6,fill);
    plat_.text(x+4,y+(h-16)/2,label,16,active?0x12291f:paper,w-8);
    return hot && m.down;
}
void App::draw(){
    plat_.clear(16,23,28);
    plat_.text(48,18,panel_==Panel::Review?"Analysis":"Your board",20,paper);
    plat_.rounded_rect(430,12,130,31,7,0x202d34);
    plat_.text(436,20,to_string(rating_.elo)+" Elo",16,mint,118);
    draw_board();
    plat_.rounded_rect(576,12,428,562,12,line_color);
    plat_.rounded_rect(577,13,426,560,11,card);
    switch(panel_){
        case Panel::Play: draw_play();break;
        case Panel::Settings: draw_settings();break;
        case Panel::Saves: draw_storage();break;
        case Panel::Review: draw_review();break;
        case Panel::Online: draw_online();break;
    }
    if(panel_==Panel::Review){
        if(button(576,586,208,38,"Return to board",true)) leave_review();
        if(button(796,586,208,38,"Export PGN")) save_file(games_[game_idx_]);
    }else if(online_game_ && result_==GameResult::Active){
        plat_.text(576,598,"ONLINE / UNRATED",14,mint,208);
        if(button(796,586,208,38,"Disconnect"))close_online();
    }else{
        if(button(576,586,100,38,"Settings",panel_==Panel::Settings)) {
            if(panel_==Panel::Online){net_.close();hello_sent_=false;}
            panel_=panel_==Panel::Settings?Panel::Play:Panel::Settings;notice_.clear();
        }
        if(button(684,586,100,38,"Saves",panel_==Panel::Saves)){
            if(panel_==Panel::Online){net_.close();hello_sent_=false;}
            panel_=panel_==Panel::Saves?Panel::Play:Panel::Saves;
            for(int i=0;i<NUM_TC;++i) if(string(tc_.name)==TC_NAMES[i]) storage_tc_idx_=i;
            refresh_slots();notice_.clear();
        }
        if(button(792,586,100,38,"Open PGN")){
            if(panel_==Panel::Online){net_.close();hello_sent_=false;panel_=Panel::Play;}
            if(engine_thinking_) notice_="Wait for Black to move.";
            else open_file(plat_.pick_pgn(false));
        }
        if(button(900,586,104,38,"Online",panel_==Panel::Online)){
            if(panel_==Panel::Online){net_.close();hello_sent_=false;panel_=Panel::Play;}
            else {net_.close();hello_sent_=false;net_notice_.clear();panel_=Panel::Online;}
        }
    }
    plat_.text(48,605,notice_.empty()?(panel_==Panel::Review?"← / →  Step through moves    •    Esc to return":"Click a piece to move   ·   F11 fullscreen"):notice_,14,notice_.empty()?muted:mint,512);
}
void App::draw_board(){
    bool reviewMode=panel_==Panel::Review;
    Board& b=reviewMode?review_:board_;
    bool check=b.in_check(b.side);
    auto mouse=plat_.mouse();
    bool flipped=online_game_ && local_color_==BLACK && !reviewMode;
    if(panel_==Panel::Play && result_==GameResult::Active && promotion_<0 && !offer_ && !resign_ &&
       mouse.down && mouse.x>=48 && mouse.x<560 && mouse.y>=56 && mouse.y<568 && local_turn()){
        int f=(mouse.x-48)/64,r=7-(mouse.y-56)/64;
        if(flipped){f=7-f;r=7-r;}
        handle_click(r*8+f);
    }
    // Rating changes board materials only. Every tier retains native rendering
    // and the same crisp, original piece set.
    static const unsigned colors[][2]={{0x779288,0xe5dcca},{0x778c9c,0xe0e6e7},{0xa17a65,0xe8d4b7},{0x9b9277,0xe4d8b9}};
    auto piece=[&](int x,int y,Piece p){draw_piece_art(plat_,x,y,p);};
    draw_eval();
    box(46,54,516,516,0x394950);
    Move last;
    if(reviewMode && ply_) last=games_[game_idx_].moves[ply_-1].move;
    else if(!reviewMode && !uci_moves_.empty()){
        auto& u=uci_moves_.back();
        last.from=u[0]-'a'+8*(u[1]-'1'); last.to=u[2]-'a'+8*(u[3]-'1');
    }
    for(int s=0;s<64;++s){
        int f=s%8,r=s/8;
        int screen_f=flipped?7-f:f, screen_r=flipped?r:7-r;
        int x=48+64*screen_f,y=56+64*screen_r;
        if(screen_f==0) plat_.text(21,y+25,to_string(r+1),14,muted,24);
        if(screen_r==7) plat_.text(x,575,string(1,char('a'+f)),14,muted,64);
        unsigned c=colors[int(rating_.tier)][(r+f)%2];
        if(last.from!=last.to && (s==last.from || s==last.to)) c=(r+f)%2?0xe7d59f:0xb4b47d;
        if(!reviewMode && s==sel_sq_) c=0x8fd7b6;
        if(check && b.at(s)==make_piece(b.side,KING)) c=0xe57368;
        box(x,y,64,64,c);
        if(!reviewMode && settings_.show_legal_hints && local_turn())
            for(auto m:legal_) if(m.from==sel_sq_ && m.to==s){
                if(b.is_empty(s)) plat_.ellipse(x+32.f,y+32.f,5.f,5.f,0x3c6d5c);
                else plat_.draw_rect(x+2,y+2,60,60,197,49,61);
            }
        bool hidden=punishment_ && s==punish_square_ && now_ms()-punish_start_>=1300;
        if(!hidden && (reviewMode || !animating_ || s!=anim_to_)) piece(x,y,b.at(s));
    }
    if(!reviewMode && animating_){
        float t=anim_t_*anim_t_*(3-2*anim_t_);
        auto coord=[&](int a,int z){return int(64*(a+(z-a)*t));};
        auto fx=[&](int s){return flipped?7-s%8:s%8;};
        auto ry=[&](int s){return flipped?s/8:7-s/8;};
        piece(48+coord(fx(anim_from_),fx(anim_to_)),56+coord(ry(anim_from_),ry(anim_to_)),b.at(anim_to_));
    }
}
void App::draw_eval(){
    if(online_game_ && panel_!=Panel::Review)return;
    int cp=eval_cp_;
    bool known=eval_known_ && eval_ply_==int(uci_moves_.size()),mate=eval_mate_;
    int mate_in=eval_mate_in_;
    if(panel_==Panel::Review){
        known=false;
        if(ply_>0 && ply_<=int(games_[game_idx_].moves.size())){
            const auto& m=games_[game_idx_].moves[ply_-1];
            if(m.has_eval){cp=int(m.eval_cp);known=true;mate=m.eval_mate!=0;mate_in=m.eval_mate;}
        }
    }else if(result_==GameResult::White || result_==GameResult::Black || result_==GameResult::Draw){
        known=true;mate=false;cp=result_==GameResult::White?10000:result_==GameResult::Black?-10000:0;
    }
    double fraction=known?0.5+0.5*std::tanh(double(cp)/430.0):0.5;
    int light=std::clamp(int(std::lround(fraction*512)),0,512);
    box(6,56,13,512,0x29343c);
    box(6,568-light,13,light,0xf2ead9);
    plat_.line(6,312,18,312,0x89969b);
    char label[24];
    if(!known)std::snprintf(label,sizeof label,"--");
    else if(mate)std::snprintf(label,sizeof label,"%sM%d",cp<0?"-":"+",std::abs(mate_in));
    else if(std::abs(cp)>=9999)std::snprintf(label,sizeof label,"%s",cp>0?"1-0":"0-1");
    else std::snprintf(label,sizeof label,"%+.1f",cp/100.0);
    plat_.text(5,34,label,14,paper,43);
}
void App::draw_play(){
    plat_.text(596,30,online_game_?"Online match":vs_engine_?"Vs "+evil_name():"Local match",20,paper,278);
    plat_.rounded_rect(900,24,84,31,7,ink);
    plat_.text(902,31,tc_.name,16,mint,80);
    for(int i=0;i<2;i++){
        int x=596+i*200,sec=(clock_.remaining(Color(i))+999)/1000;
        char time[32]; std::snprintf(time,sizeof time,"%02d:%02d",sec/60,sec%60);
        bool on=board_.side==i && result_==GameResult::Active;
        plat_.rounded_rect(x,69,188,66,8,on?0x639e85:line_color);
        plat_.rounded_rect(x+1,70,186,64,7,on?0x244b3d:ink);
        plat_.ellipse(x+15,86,4,4,i?0x78919b:0xe8e1d4);
        plat_.text(x+25,80,i?"Black":"White",14,on?mint:muted);
        plat_.text(x+6,100,online_game_?"--":time,26,on?paper:0xc4ced0,176);
    }
    string state=end_msg_;
    if(state.empty()) {
        state=vs_engine_&&position_eval_pending()?"Evaluating position…":engine_thinking_?"Opponent thinking…":board_.side==WHITE?"White to move":"Black to move";
        if(board_.in_check(board_.side)) state+="  /  Check";
    }
    plat_.text(596,145,state,16,mint,388);
    if(vs_engine_&&!online_game_){
        plat_.text(596,177,"Blunders "+to_string(blunders_.count)+"/6",14,blunders_.count>=4?danger:muted);
        for(int i=0;i<6;++i)plat_.rounded_rect(770+i*35,178,29,10,4,i<blunders_.count?danger:0x3b4c54);
    }else{
        plat_.line(596,184,984,184,line_color);
    }
    plat_.rounded_rect(596,202,388,155,8,ink);
    plat_.text(608,210,"MOVES",14,muted);
    plat_.text(694,210,"White",14,muted,115);
    plat_.text(840,210,"Black",14,muted,115);
    plat_.line(608,233,972,233,line_color);
    int rows=(int(hist_.size())+1)/2;
    if(!rows) plat_.text(608,273,"No moves yet",14,muted,364);
    int top=std::max(0,rows-5);
    for(int r=top;r<rows;r++){
        int y=239+22*(r-top);
        if((r-top)%2==0)plat_.rounded_rect(604,y-1,372,20,3,0x1c282f);
        plat_.text(614,y,to_string(r+1)+".",14,muted);
        for(int i=0;i<2;++i) if(2*r+i<int(hist_.size()))
            plat_.text(694+146*i,y,hist_[2*r+i],14,2*r+i==int(hist_.size())-1?mint:paper,115);
    }
    if(promotion_>=0){
        plat_.text(596,376,"Promote pawn",20,mint);
        const char* names[]={"Knight","Bishop","Rook","Queen"};
        for(int i=0;i<4;i++) if(button(596+98*i,414,94,36,names[i],i==3)){
            for(auto m:legal_) if(m.from==sel_sq_ && m.to==promotion_ && m.promo==i+1){play(m);return;}
        }
        return;
    }
    if(offer_ || resign_){
        plat_.text(596,376,offer_?evil_name()+" offers a draw":"Resign this game?",20,mint,388);
        if(button(596,414,188,38,offer_?"Accept":"Resign",true)){
            if(offer_) finish(GameResult::Draw,"Draw by agreement");
            else if(online_game_){
                if(net_.send_line("RESIGN"))finish(local_color_==WHITE?GameResult::Black:GameResult::White,"You resigned");
                else finish(GameResult::Aborted,"Connection lost");
            }
            else if(board_.side==WHITE) finish(GameResult::Black,"White resigns");
            else finish(GameResult::White,"Black resigns");
        }
        if(button(796,414,188,38,offer_?"Decline":"Cancel")) resign_=offer_=false;
        return;
    }
    // Original in-game chat presentation: avatar, sender and bubble.
    if(online_game_){
        plat_.text(596,378,"DIRECT MATCH",14,mint);
        plat_.text(596,407,result_==GameResult::Active?(local_turn()?"Your move.":"Waiting for your friend."):"Match finished.",16,paper,388);
    }else{
        plat_.rounded_rect(596,368,388,83,8,0x242f37);
        draw_evil_avatar(profile_,606,376,64);
        plat_.text(680,376,"Evil "+profile_.name,16,danger,294);
        plat_.line(680,395,970,395,line_color);
        string msg=last_comment_.empty()?"Make your move. I'll be watching.":last_comment_;
        for(int row=0;row<3 && !msg.empty();++row){
            auto cut=msg.size()>37?msg.rfind(' ',37):string::npos;
            if(cut==0 || (cut==string::npos && msg.size()>37))cut=37;
            plat_.text(680,400+row*16,msg.substr(0,cut),14,paper,294);
            msg=cut==string::npos?string{}:msg.substr(cut+(msg[cut]==' '?1:0));
        }
    }
    if(button(596,463,188,38,"Review game")){
        if(online_game_ && result_==GameResult::Active) notice_="Review is available after the match.";
        else if(engine_thinking_) notice_="Wait for Black to move.";
        else if(hist_.empty()) notice_="Play a move before reviewing.";
        else load_saved_game(snapshot());
        return;
    }
    if(button(796,463,188,38,"Export PGN")){
        PGNGame g;
        if(parse_pgn_one(snapshot().pgn,g)) save_file(g);
    }
    if((!online_game_ || result_!=GameResult::Active) && button(596,513,188,38,"New game",true)) panel_=Panel::Settings;
    if(result_==GameResult::Active && !engine_thinking_ && button(796,513,188,38,"Resign")) resign_=true;
}
void App::draw_settings(){
    plat_.text(596,31,"Game settings",26,paper);
    plat_.text(596,67,"NEXT GAME",14,muted);
    if(button(596,89,388,34,"Time control     "+settings_.tc_name)){
        for(int i=0;i<6;++i) if(settings_.tc_name==TC_NAMES[i]){settings_.tc_name=TC_NAMES[(i+1)%6]; break;}
    }
    if(button(596,128,388,34,settings_.vs_engine_default?"Opponent     "+evil_name():"Opponent     Local player"))
        settings_.vs_engine_default=!settings_.vs_engine_default;
    if(settings_.vs_engine_default){
        int target=settings_.engine_elo==0?Opponent::calibrate_engine_elo(rating_.elo):settings_.engine_elo;
        plat_.text(596,171,"Bot strength",14,paper);
        plat_.text(778,168,to_string(target)+" Elo",20,mint,206);
        if(button(596,194,78,31,"Auto",settings_.engine_elo==0))settings_.engine_elo=0;
        if(button(680,194,42,31,"−"))settings_.engine_elo=std::max(1320,target-50);
        if(button(942,194,42,31,"+"))settings_.engine_elo=std::min(3190,target+50);
        // Click anywhere along the rail to select a target (10 Elo steps).
        constexpr int sx=732,sw=200,sy=209;
        auto m=plat_.mouse();
        if(m.down && m.x>=sx-4 && m.x<=sx+sw+4 && m.y>=194 && m.y<225)
            settings_.engine_elo=std::clamp(1320+10*int(std::lround((m.x-sx)*187.f/sw)),1320,3190);
        target=settings_.engine_elo==0?Opponent::calibrate_engine_elo(rating_.elo):settings_.engine_elo;
        int fill=int(std::lround(sw*float(target-1320)/1870.f));
        plat_.rounded_rect(sx,sy-3,sw,6,3,0x44535f);
        if(fill>0)plat_.rounded_rect(sx,sy-3,fill,6,3,mint);
        plat_.ellipse(sx+fill,sy,6,6,paper);
        plat_.text(sx,225,"1320",14,muted);
        plat_.text(sx+sw-42,225,"3190",14,muted,42);
    }else{
        plat_.text(596,190,"Strength applies to bot games.",14,muted,388);
    }
    plat_.text(596,252,"BOARD AND AUDIO",14,muted);
    if(button(840,244,144,29,"Evil profile")){
        if(engine_thinking_)notice_="Wait for the engine to finish its move.";
        else open_profile(false);
        return;
    }
    auto toggle=[&](int y,string name,bool& value){
        auto m=plat_.mouse();
        bool hot=m.x>=596 && m.x<984 && m.y>=y && m.y<y+31;
        if(hot&&m.down)value=!value;
        plat_.rounded_rect(596,y,388,31,6,hot?0x293b43:ink);
        plat_.text(606,y+8,name,16,paper);
        plat_.rounded_rect(928,y+5,44,21,10,value?0x548d74:0x46545d);
        plat_.ellipse(value?961:939,y+15.5f,8,8,paper);
    };
    toggle(282,"Legal moves",settings_.show_legal_hints);
    toggle(319,"Animations",settings_.animations_enabled);
    toggle(356,"Sound",settings_.sound_enabled);
    if(button(596,394,82,32,"−")) settings_.volume=std::max(0,settings_.volume-10);
    if(button(902,394,82,32,"+")) settings_.volume=std::min(100,settings_.volume+10);
    plat_.text(680,402,"Volume   "+to_string(settings_.volume)+"%",16,paper,220);
    plat_.set_volume(settings_.volume); plat_.set_sound_enabled(settings_.sound_enabled);
    if(button(596,437,388,38,"Save settings and return")){
        notice_=settings_.save(Settings::default_path())?"Settings saved":"Could not save settings";
        panel_=Panel::Play;
    }
    if(button(596,485,188,42,"Start new game",true)){
        bool saved=settings_.save(Settings::default_path());
        start_new_game();
        if(!saved)notice_="Could not save settings; applied for this game.";
        return;
    }
    if(button(796,485,188,42,"Test king laser")) {
        if(online_game_)notice_="The laser test is available in offline games.";
        else start_laser_preview();
    }
}
void App::refresh_slots(){
    pending_=-1;
    slots_=storage_.list_slots(TC_NAMES[storage_tc_idx_]);
    recent_=storage_.list_recent();
}
void App::draw_storage(){
    plat_.text(596,36,"Saved games",26,paper);
    auto tc=TC_NAMES[storage_tc_idx_];
    if(pending_>=0){
        string action=deleting_?"Delete":"Overwrite";
        plat_.text(596,144,action+" "+tc+" slot "+to_string(pending_+1)+"?",20,paper);
        if(button(596,196,188,40,action,true)){
            bool ok=deleting_?storage_.delete_manual(tc,pending_):storage_.save_manual(tc,pending_,snapshot(),true);
            notice_=ok?(deleting_?"Game deleted":"Game saved"):"Could not update slot";
            refresh_slots();
        }
        if(button(796,196,188,40,"Cancel")) pending_=-1;
        return;
    }
    for(int i=0;i<6;i++) if(button(596+i*65,79,61,32,TC_NAMES[i],storage_tc_idx_==i)){
        storage_tc_idx_=i;refresh_slots();return;
    }
    for(int i=0;i<5;i++){
        int y=126+i*43;
        bool used=!slots_[i].id.empty();
        string label=to_string(i+1)+(used?"    "+slots_[i].result:"    Empty");
        if(button(596,y,148,34,label) && used){load_saved_game(slots_[i]);return;}
        if(button(752,y,108,34,"Save")){
            if(used){pending_=i;deleting_=false;}
            else{
                notice_=storage_.save_manual(tc,i,snapshot(),false)?"Game saved":"Save failed. Check the slot.";
                refresh_slots();
            }
            return;
        }
        if(used && button(868,y,116,34,"Delete")){pending_=i;deleting_=true;return;}
    }
    plat_.text(596,350,"RECENT LOCAL GAMES",14,mint);
    if(recent_.empty()) plat_.text(596,392,"No completed local games yet",16,muted);
    for(int i=0;i<int(recent_.size()) && i<5;i++){
        auto& g=recent_[i];
        if(button(596,378+36*i,388,32,g.tc_name+"     "+to_string(g.uci_moves.size())+" plies     "+g.result)){
            load_saved_game(g);return;
        }
    }
}
void App::load_saved_game(const SavedGame& saved){
    if(engine_thinking_){notice_="Wait for Black to move.";return;}
    PGNGame g;
    g.result=saved.result;
    g.tags["White"]=saved.white; g.tags["Black"]=saved.black;
    Board b;
    if(!saved.starting_fen.empty() && !b.set_fen(saved.starting_fen)){notice_="Invalid starting position";return;}
    g.starting_fen=b.get_fen();
    for(auto& u:saved.uci_moves){
        PGNMove pm;
        if(!apply_uci(b,u,pm.move)){notice_="Invalid move in saved game";return;}
        pm.uci=u; pm.san=move_to_san(b,pm.move);
        b.make(pm.move);g.moves.push_back(pm);
    }
    g.ok=true;
    games_={std::move(g)};
    review(0);
}
void App::open_file(string path){
    if(path.empty()) return;
    std::ifstream file(fs::u8path(path),std::ios::binary|std::ios::ate);
    if(!file || file.tellg()>4*1024*1024){notice_="Cannot open PGN (4 MB limit)";return;}
    file.seekg(0);
    string contents((std::istreambuf_iterator<char>(file)),{});
    if(contents.starts_with("\xef\xbb\xbf")) contents.erase(0,3);
    std::vector<PGNGame> parsed;
    if(!parse_pgn(contents,parsed)){notice_="No readable games in PGN";return;}
    analyzer_.stop();
    games_=std::move(parsed);
    review(0);
}
void App::save_file(const PGNGame& g){
    auto path=plat_.pick_pgn(true);
    if(path.empty()) return;
    std::ofstream file(fs::u8path(path));
    file<<export_pgn(g);
    file.close();
    notice_=file?"PGN exported":"Could not write PGN";
}
void App::review(int index){
    analyzer_.stop();
    panel_=Panel::Review;
    game_idx_=index;
    animating_=false;
    notice_.clear();
    progress_=0;
    auto& g=games_[index];
    scores_.assign(g.moves.size(),0);
    seek(int(g.moves.size()));
    analyzing_=!g.moves.empty() && analyzer_.start(engine_path_) &&
        analyzer_.analyze(g,10,1,[this](int i,double cp,string,string){scores_[i]=cp; progress_=i+1;});
    if(!analyzing_) notice_="Replay only. Evaluation engine unavailable.";
}
void App::seek(int ply){
    auto& g=games_[game_idx_];
    ply_=std::clamp(ply,0,int(g.moves.size()));
    review_.set_fen(g.starting_fen);
    for(int i=0;i<ply_;i++) review_.make(g.moves[i].move);
}
void App::leave_review(){
    analyzer_.stop();
    analyzing_=false;
    panel_=Panel::Play;
    notice_.clear();
    if(!online_game_ && result_==GameResult::Active) configure_engine();
    clock_.last_tick_ms=now_ms();
}
void App::draw_review(){
    auto& g=games_[game_idx_];
    if(analyzing_ && !analyzer_.is_busy()){
        g=analyzer_.last_result();
        analyzing_=false;
        if(!g.error.empty()) notice_=g.error;
    }
    int count=int(g.moves.size());
    if(plat_.key_pressed(SDLK_LEFT)) seek(ply_-1);
    if(plat_.key_pressed(SDLK_RIGHT)) seek(ply_+1);
    if(plat_.key_pressed(SDLK_HOME)) seek(0);
    if(plat_.key_pressed(SDLK_END)) seek(count);
    plat_.text(596,37,"Review    "+to_string(game_idx_+1)+" / "+to_string(games_.size()),20,paper);
    if(games_.size()>1){
        if(button(846,29,64,36,"Prev")){review((game_idx_+int(games_.size())-1)%int(games_.size()));return;}
        if(button(920,29,64,36,"Next")){review((game_idx_+1)%int(games_.size()));return;}
    }
    plat_.text(596,82,analyzing_?"Analyzing   "+to_string(progress_.load())+" / "+to_string(count):"White evaluation     /     "+g.result,16,mint);
    plat_.rounded_rect(596,114,388,110,8,ink);
    plat_.line(596,169,983,169,0x395367);
    auto xpos=[&](int p){return 596+387*p/std::max(1,count);};
    int old=169;
    for(int i=0;i<count;i++){
        if(i>=progress_.load() && !g.moves[i].has_eval) break;
        double cp=i<progress_.load()?scores_[i]:g.moves[i].eval_cp;
        int y=169-int(std::clamp(cp/10.,-52.,52.));
        plat_.line(xpos(i),old,xpos(i+1),y,mint);old=y;
    }
    auto m=plat_.mouse();
    if(m.down && m.x>=596 && m.x<984 && m.y>=114 && m.y<224) seek(((m.x-596)*count+193)/387);
    plat_.line(xpos(ply_),114,xpos(ply_),223,0xf7c470);
    string status="Ply "+to_string(ply_)+" / "+to_string(count);
    if(ply_){
        auto& move=g.moves[ply_-1];
        status+="     "+move.san+"     "+move.label;
        if(move.has_eval){
            char score[32];std::snprintf(score,sizeof score,"   %+.2f",move.eval_cp/100.);
            status+=move.eval_mate?"   M"+to_string(int(move.eval_mate)):string(score);
        }
    }
    plat_.text(596,240,status,16,paper,388);
    int top=std::clamp(ply_-6,0,std::max(0,count-12));
    for(int i=0;i<12 && top+i<count;i++){
        int p=top+i;
        if(button(596+(i%2)*198,275+37*(i/2),190,32,to_string(p+1)+"    "+g.moves[p].san,p+1==ply_)) seek(p+1);
    }
    if(button(596,508,92,40,"Start")) seek(0);
    if(button(694,508,92,40,"Back")) seek(ply_-1);
    if(button(792,508,92,40,"Forward")) seek(ply_+1);
    if(button(890,508,94,40,"End")) seek(count);
}
}
