#pragma once
#include "core.h"
#include "Rating.h"
#include "platform.h"
#include "Opponent.h"
#include "Commentary.h"
#include "Analysis.h"
#include "Storage.h"
#include "Settings.h"
#include <atomic>
#include <deque>
#include "Online.h"
#include "EvilProfile.h"
#include "BlunderCounter.h"

namespace egochess {
enum class GameResult { Active, White, Black, Draw, Aborted };
class App {
public:
    bool init();
    void run();
    void shutdown();
private:
    Platform plat_;
    EvilProfile profile_,draft_;
    std::string evil_name() const { return "Evil "+profile_.name; }
    std::filesystem::path profile_dir_;
    bool profile_open_=false,profile_first_=false;
    int eye_step_=2;
    std::string profile_notice_;
    void open_profile(bool first);
    void close_profile(bool save);
    void draw_profile();
    void draw_evil_avatar(const EvilProfile&,int x,int y,int size);
    BlunderCounter blunders_;
    bool punishment_=false, laser_preview_=false;
    int punish_square_=-1;
    uint64_t punish_start_=0;
    bool position_eval_pending() const;
    void start_punishment();
    void start_laser_preview();
    void draw_punishment();
    void draw_beam(float x,float y,float tx,float ty,float width);
    void discard_draft_photo();
    void load_profile_photo(EvilProfile&);
    void select_photo(const std::string& selected);
    Board board_,review_;
    Clock clock_;
    TimeControl tc_=TC_3_2;
    UCIEngine engine_;
    UCIEngine live_eval_engine_;
    struct EvalJob { std::string fen; int ply; Color side; bool queen; };
    std::deque<EvalJob> eval_jobs_;
    bool eval_busy_=false, eval_ok_=false, eval_known_=false, eval_mate_=false;
    int eval_cp_=0, eval_mate_in_=0, eval_ply_=-1, previous_cp_=0, previous_ply_=-1;
    uint64_t eval_deadline_=0;
    void queue_eval(bool queen=false);
    void poll_eval();
    void stop_eval();
    void draw_eval();
    Online net_;
    bool online_game_=false, hello_sent_=false;
    Color local_color_=WHITE;
    uint64_t connection_deadline_=0;
    std::string peer_ip_, net_notice_;
    void poll_online();
    void draw_online();
    void reset_game(bool online);
    void close_online();
    bool local_turn() const;
    Opponent opponent_{engine_};
    Commentary commentary_;
    RatingState rating_;
    Storage storage_;
    Settings settings_;
    enum class Panel { Play, Settings, Saves, Review, Online };
    Panel panel_=Panel::Play;
    GameResult result_=GameResult::Active;
    bool vs_engine_=false, engine_thinking_=false, offer_=false, resign_=false;
    int game_engine_elo_=1350;
    int sel_sq_=-1, promotion_=-1, rating_at_start_=3000, next_offer_=0;
    std::vector<Move> legal_;
    std::vector<std::string> hist_,uci_moves_;
    std::string end_msg_,last_comment_,notice_,engine_path_;
    int storage_tc_idx_=2,pending_=-1;
    bool deleting_=false;
    std::array<SavedGame,SLOTS_PER_TC> slots_;
    std::vector<SavedGame> recent_;
    std::vector<PGNGame> games_;
    int game_idx_=0,ply_=0;
    std::atomic<int> progress_{0};
    std::vector<double> scores_;
    bool analyzing_=false;
    Analyzer analyzer_{engine_};
    bool animating_=false;
    int anim_from_=-1,anim_to_=-1;
    float anim_t_=0;
    uint64_t anim_start_ms_=0,deadline_=0;
    static constexpr int ANIM_MS=120;
    uint64_t now_ms() const;
    void start_new_game();
    void configure_engine();
    void poll_engine();
    void handle_click(int sq);
    void play(Move m,bool remote=false);
    void finish(GameResult result,std::string message);
    SavedGame snapshot();
    void comment_on_move(const Board&,const Move&);
    void begin_anim(int,int);
    void update_anim();
    void play_move_sfx(const Board&,const Move&);
    void draw();
    void draw_board();
    void draw_play();
    void draw_settings();
    void draw_storage();
    void refresh_slots();
    void draw_review();
    void seek(int ply);
    void review(int index);
    void leave_review();
    void open_file(std::string path);
    void load_saved_game(const SavedGame&);
    void save_file(const PGNGame&);
    bool button(int x,int y,int w,int h,const std::string&,bool active=false);
    void box(int x,int y,int w,int h,unsigned color);
};
}
