#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <initializer_list>
#include <utility>
struct TTF_Font;
struct SDL_Texture;

struct SDL_Window;
struct SDL_Renderer;
struct SDL_AudioStream;

namespace egochess {

struct MouseEvent {
    bool down=false, up=false;
    int x=0, y=0;
};

class Platform {
public:
    bool init(const char* title, int w, int h);
    bool pump_events();
    void present();
    void shutdown();
    void set_wide_layout(bool enabled) { wide_layout_=enabled; }
    bool draw_piece_sprite(int x,int y,bool white,int kind);

    void clear(unsigned char r, unsigned char g, unsigned char b);
    void fill_rect(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b);
    void draw_rect(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b);


    // Simple synthesized SFX (no asset files). Safe no-op if audio unavailable.
    void set_sound_enabled(bool on) { sound_enabled_ = on; }
    void set_volume(int v) { volume_ = v < 0 ? 0 : (v > 100 ? 100 : v); }
    void play_move_sound();
    void play_capture_sound();
    void play_check_sound();
    void play_game_end_sound();

    int width() const { return w_; }
    int height() const { return h_; }
    const MouseEvent& mouse() const { return mouse_; }
    bool key_escape() const { return escape_; }
    bool key_pressed(int key) const { return key_==key; }
    std::string dropped, typed;
    void text_input(bool enabled);
    std::string pick_photo();
    bool load_avatar(const std::string& path);
    bool import_avatar(const std::string& path,const std::string& output);
    void clear_avatar();
    bool draw_avatar_photo(int x,int y,int size);
    void text(int x,int y,const std::string& value,int size=16,unsigned rgb=0xeaf2f5,int centerWidth=0);
    void rounded_rect(int x,int y,int w,int h,int radius,unsigned rgb);
    void line(int x,int y,int x2,int y2,unsigned rgb);
    void polygon(float x,float y,float scale,unsigned rgb,std::initializer_list<std::pair<float,float>> points);
    void ellipse(float x,float y,float rx,float ry,unsigned rgb);
    std::string clipboard() const;
    std::string pick_pgn(bool save);


private:
    int key_=0;
    float raster_scale_=0.0f;
    float view_scale_=1.f, view_x_=0.f, view_y_=0.f, side_scale_=1.f;
    bool wide_layout_=false;
    int pixel_w_=1024,pixel_h_=640,window_w_=1024,window_h_=640;
    void update_viewport();
    void map_mouse(float x,float y);
    bool custom_chrome_=false, native_hit_test_=false;
    float chrome_scale_=1.f, chrome_h_px_=0.f, chrome_h_window_=0.f, chrome_btn_window_=46.f;
    int chrome_pressed_=-1;
    TTF_Font* chrome_font_=nullptr;
    SDL_Texture* chrome_title_=nullptr;
    float chrome_raster_=0.f;
    int chrome_button(float x,float y) const;
    void draw_chrome();
    void free_chrome();
    float px(float x) const {return view_x_+(x<=568.f?x*view_scale_:568.f*view_scale_+(x-568.f)*side_scale_);}
    float py(float y) const {return view_y_+y*view_scale_;}
    bool update_raster_scale();
    std::map<int,TTF_Font*> fonts_;
    std::map<std::string,SDL_Texture*> cache_;
    void ensure_audio();
    void beep(float freq_hz, int ms, float vol_scale);

    SDL_Texture* pieces_[12]{};
    bool piece_failed_[12]{};
    SDL_Texture* avatar_=nullptr;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_AudioStream* audio_ = nullptr;
    unsigned int audio_dev_ = 0;
    int w_=0, h_=0;
    MouseEvent mouse_;
    bool escape_=false;
    bool sound_enabled_ = true;
    int volume_ = 70;
    bool audio_ok_ = false;
};

}
