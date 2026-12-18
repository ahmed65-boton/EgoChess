#include "platform.h"
#include "../app/PieceSprites.h"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <wrl/client.h>
#endif
#include <cmath>
#include <algorithm>
#include <vector>
#include <filesystem>

namespace egochess {

bool Platform::init(const char* title, int w, int h) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    }
    window_ = SDL_CreateWindow(title, w, h+34, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_BORDERLESS);
    if (!window_) return false;
    renderer_ = SDL_CreateRenderer(window_, nullptr);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, "software");
    if (!renderer_) return false;
    w_=w; h_=h;
    // SDL maps these hit regions to native Windows dragging and resizing.
    // Controls remain normal client pixels, so their clicks reach SDL.
    native_hit_test_=SDL_SetWindowHitTest(window_,[](SDL_Window* win,const SDL_Point* point,void* data)->SDL_HitTestResult{
        auto* self=static_cast<Platform*>(data);
        const auto flags=SDL_GetWindowFlags(win);
        if(flags&SDL_WINDOW_FULLSCREEN)return SDL_HITTEST_NORMAL;
        int ww=0,wh=0;
        if(!SDL_GetWindowSize(win,&ww,&wh))return SDL_HITTEST_NORMAL;
        const int edge=std::max(4,int(std::lround(6*self->chrome_btn_window_/46.f)));
        if(!(flags&SDL_WINDOW_MAXIMIZED)){
            bool l=point->x<edge,r=point->x>=ww-edge,t=point->y<edge,b=point->y>=wh-edge;
            if(t&&l)return SDL_HITTEST_RESIZE_TOPLEFT;
            if(t&&r)return SDL_HITTEST_RESIZE_TOPRIGHT;
            if(b&&l)return SDL_HITTEST_RESIZE_BOTTOMLEFT;
            if(b&&r)return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
            if(t)return SDL_HITTEST_RESIZE_TOP;
            if(b)return SDL_HITTEST_RESIZE_BOTTOM;
            if(l)return SDL_HITTEST_RESIZE_LEFT;
            if(r)return SDL_HITTEST_RESIZE_RIGHT;
        }
        if(point->y<self->chrome_h_window_ &&
           point->x<ww-3*self->chrome_btn_window_)return SDL_HITTEST_DRAGGABLE;
        return SDL_HITTEST_NORMAL;
    },this);
    // On Windows keep the custom frame even if SDL's hit-test hook fails.
    // The event loop then supplies native drag/resize as a fallback.
    custom_chrome_=native_hit_test_;
#ifdef _WIN32
    custom_chrome_=SDL_SetWindowBordered(window_,false);
#endif
    if(!custom_chrome_)SDL_SetWindowBordered(window_,true);
    SDL_SetWindowMinimumSize(window_,700,480);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderLogicalPresentation(renderer_,0,0,SDL_LOGICAL_PRESENTATION_DISABLED);
    update_viewport();
    if(!TTF_Init()) return false;
    if (!update_raster_scale()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Font unavailable", SDL_GetError(), window_);
        return false;
    }
    ensure_audio();
    return true;
}

// Layout units remain 1024x640; all drawing is submitted in physical pixels.
void Platform::update_viewport() {
    int pw=0,ph=0,ww=0,wh=0;
    if(!SDL_GetRenderOutputSize(renderer_,&pw,&ph)||pw<=0||ph<=0||
       !SDL_GetWindowSize(window_,&ww,&wh)||ww<=0||wh<=0)return;
    pixel_w_=pw;pixel_h_=ph;window_w_=ww;window_h_=wh;
    chrome_scale_=std::clamp(SDL_GetWindowDisplayScale(window_),.75f,4.f);
    bool show=custom_chrome_ && !(SDL_GetWindowFlags(window_)&SDL_WINDOW_FULLSCREEN);
    chrome_h_px_=show?std::round(34*chrome_scale_):0.f;
    chrome_h_window_=chrome_h_px_*wh/ph;
    chrome_btn_window_=46*chrome_scale_*ww/pw;
    const float available=std::max(1.f,ph-chrome_h_px_);
    view_scale_=std::min(float(pw)/1024.f,available/640.f);
    // Preserve a square board; allocate additional widescreen width to the sidebar.
    const float extra=std::max(0.f,pw-1024.f*view_scale_);
    const float used=wide_layout_?std::min(extra,180.f*view_scale_):0.f;
    side_scale_=view_scale_+used/456.f;
    view_x_=std::floor((extra-used)*.5f);
    view_y_=chrome_h_px_+std::floor((available-640.f*view_scale_)*.5f);
}
void Platform::map_mouse(float x,float y){
    const float vx=x*pixel_w_/window_w_-view_x_;
    mouse_.x=int(std::floor(vx<=568.f*view_scale_?vx/view_scale_:568.f+(vx-568.f*view_scale_)/side_scale_));
    mouse_.y=int(std::floor((y*pixel_h_/window_h_-view_y_)/view_scale_));
}
bool Platform::update_raster_scale() {
    const float wanted=std::clamp(view_scale_,0.25f,16.f);
    if(wanted==raster_scale_) return true;

    const char* windir=std::getenv("WINDIR");
    const std::string dir=windir ? std::string(windir)+"/Fonts/" : "/usr/share/fonts/truetype/dejavu/";
    std::map<int,TTF_Font*> replacement;
    for(int size : {14,16,20,26,48}) {
        const std::string file=windir ? (size==48?"seguisym.ttf":size>=20?"segoeuib.ttf":"segoeui.ttf") : "DejaVuSans.ttf";
        auto* font=TTF_OpenFont((dir+file).c_str(),float(size)*wanted);
        if(!font) {
            for(auto& item:replacement) TTF_CloseFont(item.second);
            return !fonts_.empty(); // preserve working fonts if a resize fails
        }
        replacement.emplace(size,font);
    }
    for(auto& item:cache_) if(item.second) SDL_DestroyTexture(item.second);
    cache_.clear();
    for(auto& item:fonts_) TTF_CloseFont(item.second);
    fonts_.swap(replacement);
    raster_scale_=wanted;
    return true;
}

void Platform::ensure_audio() {
    if (audio_ok_) return;
    SDL_AudioSpec spec{};
    spec.freq = 22050;
    spec.format = SDL_AUDIO_S16;
    spec.channels = 1;
    audio_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (audio_) {
        SDL_ResumeAudioStreamDevice(audio_);
        audio_ok_ = true;
    }
}

void Platform::beep(float freq_hz, int ms, float vol_scale) {
    if (!sound_enabled_ || !audio_ok_ || !audio_) return;
    const int sample_rate = 22050;
    int n = sample_rate * ms / 1000;
    if (n <= 0) return;
    std::vector<int16_t> buf(n);
    float amp = (volume_ / 100.f) * vol_scale * 8000.f;
    for (int i = 0; i < n; ++i) {
        float t = (float)i / sample_rate;
        float env = 1.f;
        if (i < 64) env = i / 64.f;
        if (i > n - 128) env = (n - i) / 128.f;
        float s = std::sin(2.f * 3.14159265f * freq_hz * t) * amp * env;
        buf[i] = (int16_t)s;
    }
    SDL_PutAudioStreamData(audio_, buf.data(), (int)(buf.size() * sizeof(int16_t)));
}

void Platform::play_move_sound() { beep(440.f, 40, 0.5f); }
void Platform::play_capture_sound() { beep(220.f, 60, 0.7f); }
void Platform::play_check_sound() { beep(660.f, 80, 0.6f); }
void Platform::play_game_end_sound() { beep(330.f, 120, 0.8f); beep(440.f, 150, 0.7f); }

bool Platform::pump_events() {
    key_=0; dropped.clear(); typed.clear(); mouse_.down=false; mouse_.up=false; escape_=false;
    update_viewport();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT || e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) return false;
        update_viewport();
        if(e.type==SDL_EVENT_TEXT_INPUT && e.text.text) typed+=e.text.text;
        if(e.type==SDL_EVENT_DROP_FILE && e.drop.data) dropped=e.drop.data;
        if(e.type==SDL_EVENT_KEY_DOWN) {
            key_=e.key.key; escape_=key_==SDLK_ESCAPE;
            if(key_==SDLK_F11 && !e.key.repeat) {
                SDL_SetWindowFullscreen(window_, !(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN));
            }
        }
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
            if(e.button.y<chrome_h_window_){
                chrome_pressed_=chrome_button(e.button.x,e.button.y);
#ifdef _WIN32
                if(chrome_pressed_<0 && !native_hit_test_ && custom_chrome_){
                    if(e.button.clicks>=2){
                        if(SDL_GetWindowFlags(window_)&SDL_WINDOW_MAXIMIZED)SDL_RestoreWindow(window_);
                        else SDL_MaximizeWindow(window_);
                    }else{
                        HWND hwnd=(HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window_),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr);
                        POINT pt{};GetCursorPos(&pt);
                        if(hwnd){ReleaseCapture();SendMessageW(hwnd,WM_NCLBUTTONDOWN,HTCAPTION,MAKELPARAM(pt.x,pt.y));}
                    }
                }
#endif
                continue;
            }
#ifdef _WIN32
            if(custom_chrome_ && !native_hit_test_ && !(SDL_GetWindowFlags(window_)&(SDL_WINDOW_FULLSCREEN|SDL_WINDOW_MAXIMIZED))){
                int edge=5;
                bool l=e.button.x<edge,r=e.button.x>=window_w_-edge,b=e.button.y>=window_h_-edge;
                int hit=b&&l?HTBOTTOMLEFT:b&&r?HTBOTTOMRIGHT:b?HTBOTTOM:l?HTLEFT:r?HTRIGHT:0;
                if(hit){HWND hwnd=(HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window_),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr);
                    POINT pt{};GetCursorPos(&pt);if(hwnd){ReleaseCapture();SendMessageW(hwnd,WM_NCLBUTTONDOWN,hit,MAKELPARAM(pt.x,pt.y));continue;}}
            }
#endif
            chrome_pressed_=-1;
            mouse_.down=true; map_mouse(e.button.x,e.button.y);
        }
        if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
            if(chrome_pressed_>=0 || e.button.y<chrome_h_window_){
                int released=chrome_button(e.button.x,e.button.y);
                if(released>=0 && released==chrome_pressed_){
                    chrome_pressed_=-1;
                    if(released==2)return false;
                    if(released==0)SDL_MinimizeWindow(window_);
                    else if(SDL_GetWindowFlags(window_)&SDL_WINDOW_MAXIMIZED)SDL_RestoreWindow(window_);
                    else SDL_MaximizeWindow(window_);
                }
                chrome_pressed_=-1;
                mouse_.down=false;
                continue;
            }
            mouse_.up=true; map_mouse(e.button.x,e.button.y);
        }
        if (!mouse_.down && e.type == SDL_EVENT_MOUSE_MOTION) {
            map_mouse(e.motion.x,e.motion.y);
        }
    }
    return true;
}

int Platform::chrome_button(float x,float y) const {
    if(chrome_h_window_<=0||y<0||y>=chrome_h_window_||x<0||x>=window_w_)return -1;
    float left=window_w_-3*chrome_btn_window_;
    if(x<left)return -1;
    return std::clamp(int((x-left)/chrome_btn_window_),0,2);
}
void Platform::free_chrome(){
    if(chrome_title_)SDL_DestroyTexture(chrome_title_);
    if(chrome_font_)TTF_CloseFont(chrome_font_);
    chrome_title_=nullptr;chrome_font_=nullptr;chrome_raster_=0.f;
}
void Platform::draw_chrome(){
    if(chrome_h_px_<=0)return;
    const float s=chrome_scale_,h=chrome_h_px_,bw=46*s;
    constexpr unsigned bar=0x10171c, divider=0x29363d, fg=0xc9d5d6;
    auto color=[&](unsigned c){SDL_SetRenderDrawColor(renderer_,c>>16,(c>>8)&255,c&255,255);};
    auto rect=[&](float x,float y,float w,float height,unsigned c){
        color(c);SDL_FRect r{std::round(x),std::round(y),std::round(w),std::round(height)};
        SDL_RenderFillRect(renderer_,&r);
    };
    // Small physical-pixel radii avoid a full-size UI layer or extra textures.
    auto rounded=[&](float x,float y,float w,float hh,float radius,unsigned c){
        const int r=std::max(1,int(std::round(radius)));
        rect(x,y+r,w,hh-2*r,c);rect(x+r,y,w-2*r,hh,c);
        for(int i=0;i<r;++i){
            float dy=float(r-i)-.5f;
            float inset=float(r)-std::sqrt(std::max(0.f,float(r*r)-dy*dy));
            rect(x+inset,y+i,w-2*inset,1,c);
            rect(x+inset,y+hh-i-1,w-2*inset,1,c);
        }
    };
    auto stroke=[&](float x,float y,float x2,float y2,unsigned c){
        color(c);
        const float dx=x2-x,dy=y2-y,len=std::hypot(dx,dy);
        if(len<.5f)return;
        const float nx=-dy/len*std::max(.55f,.65f*s),ny=dx/len*std::max(.55f,.65f*s);
        SDL_FColor fc{float((c>>16)&255)/255.f,float((c>>8)&255)/255.f,float(c&255)/255.f,1.f};
        SDL_Vertex v[]={
            {{x+nx,y+ny},fc,{0,0}},{{x2+nx,y2+ny},fc,{0,0}},
            {{x2-nx,y2-ny},fc,{0,0}},{{x-nx,y-ny},fc,{0,0}}};
        const int indices[]={0,1,2,0,2,3};
        SDL_RenderGeometry(renderer_,nullptr,v,4,indices,6);
    };
    // A single uninterrupted, app-specific chrome strip (no fake browser tab).
    rect(0,0,float(pixel_w_),h,bar);
    rect(0,h-1,float(pixel_w_),1,divider);
    const float cy=h*.5f;
    rounded(14*s,cy-11*s,22*s,22*s,6*s,0x25483b);
    // Original minimal crown mark; the same mint accent as the game UI.
    stroke(19*s,cy-3*s,22*s,cy+3*s,0x8fd7b6);
    stroke(22*s,cy+3*s,25*s,cy-5*s,0x8fd7b6);
    stroke(25*s,cy-5*s,28*s,cy+3*s,0x8fd7b6);
    stroke(28*s,cy+3*s,31*s,cy-3*s,0x8fd7b6);
    stroke(21*s,cy+5*s,29*s,cy+5*s,0x8fd7b6);
    if(chrome_raster_!=s){
        free_chrome();
        const char* win=std::getenv("WINDIR");
        const std::string path=win?std::string(win)+"/Fonts/segoeuib.ttf":"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
        chrome_font_=TTF_OpenFont(path.c_str(),15*s);
        if(chrome_font_){
            auto surface=TTF_RenderText_Blended(chrome_font_,"EgoChess",8,SDL_Color{235,242,240,255});
            if(surface){
                chrome_title_=SDL_CreateTextureFromSurface(renderer_,surface);SDL_DestroySurface(surface);
                if(chrome_title_)SDL_SetTextureScaleMode(chrome_title_,SDL_SCALEMODE_LINEAR);
            }
        }
        chrome_raster_=s;
    }
    if(chrome_title_){
        float tw=0,th=0;
        if(SDL_GetTextureSize(chrome_title_,&tw,&th)){
            SDL_FRect dst{std::round(45*s),std::round((h-th)/2),tw,th};
            SDL_RenderTexture(renderer_,chrome_title_,nullptr,&dst);
        }
    }
    float mx=0,my=0;SDL_GetMouseState(&mx,&my);
    const int hot=chrome_button(mx,my);
    const bool maximized=(SDL_GetWindowFlags(window_)&SDL_WINDOW_MAXIMIZED)!=0;
    for(int i=0;i<3;++i){
        const float x=pixel_w_-(3-i)*bw,cx=x+bw*.5f;
        const unsigned hover= i==2 ? (chrome_pressed_==i?0x98414b:0x71353f) :
                                     (chrome_pressed_==i?0x3d535d:0x293942);
        if(hot==i)rounded(x+5*s,cy-12*s,bw-10*s,24*s,6*s,hover);
        const unsigned icon=hot==i?0xffffff:fg;
        if(i==0)stroke(cx-5*s,cy+2*s,cx+5*s,cy+2*s,icon);
        else if(i==1){
            if(maximized){
                // Restore icon: overlapping windows with clear front edge.
                stroke(cx-2*s,cy-6*s,cx+6*s,cy-6*s,icon);
                stroke(cx+6*s,cy-6*s,cx+6*s,cy+2*s,icon);
                stroke(cx-6*s,cy-2*s,cx+2*s,cy-2*s,icon);
                stroke(cx+2*s,cy-2*s,cx+2*s,cy+6*s,icon);
                stroke(cx+2*s,cy+6*s,cx-6*s,cy+6*s,icon);
                stroke(cx-6*s,cy+6*s,cx-6*s,cy-2*s,icon);
            }else{
                stroke(cx-5*s,cy-5*s,cx+5*s,cy-5*s,icon);
                stroke(cx+5*s,cy-5*s,cx+5*s,cy+5*s,icon);
                stroke(cx+5*s,cy+5*s,cx-5*s,cy+5*s,icon);
                stroke(cx-5*s,cy+5*s,cx-5*s,cy-5*s,icon);
            }
        }else{
            stroke(cx-5*s,cy-5*s,cx+5*s,cy+5*s,icon);
            stroke(cx-5*s,cy+5*s,cx+5*s,cy-5*s,icon);
        }
    }
}
void Platform::present() {
    if (!renderer_) return;
    draw_chrome();
    SDL_RenderPresent(renderer_);
}

void Platform::shutdown() {
    if (audio_) {
        SDL_DestroyAudioStream(audio_);
        audio_ = nullptr;
    }
    clear_avatar();
    for(auto& tex:pieces_)if(tex){SDL_DestroyTexture(tex);tex=nullptr;}
    free_chrome();
    for(auto& item:cache_) if(item.second) SDL_DestroyTexture(item.second);
    cache_.clear();
    for(auto& item:fonts_) TTF_CloseFont(item.second);
    fonts_.clear();
    raster_scale_=0.0f;
    TTF_Quit();
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
    renderer_=nullptr; window_=nullptr;
    audio_ok_ = false;
}

void Platform::clear(unsigned char r, unsigned char g, unsigned char b) {
    if (!renderer_) return;
    update_viewport();
    update_raster_scale();
    SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
    SDL_RenderClear(renderer_);
    fill_rect(0,0,1024,640,r,g,b);
}

void Platform::fill_rect(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b) {
    if (!renderer_) return;
    SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
    SDL_FRect rc{std::round(px(x)),std::round(py(y)),std::round(px(x+w))-std::round(px(x)),std::round(py(y+h))-std::round(py(y))};
    SDL_RenderFillRect(renderer_, &rc);
}

void Platform::draw_rect(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b) {
    if (!renderer_) return;
    SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
    SDL_FRect rc{std::round(px(x)),std::round(py(y)),std::round(px(x+w))-std::round(px(x)),std::round(py(y+h))-std::round(py(y))};
    SDL_RenderRect(renderer_, &rc);
}

// Single convex rounded shape; rendered at the display's real resolution.
void Platform::rounded_rect(int x,int y,int w,int h,int radius,unsigned rgb){
    if(w<=0||h<=0)return;
    const float r=float(std::clamp(radius,0,std::min(w,h)/2));
    if(r<=0){fill_rect(x,y,w,h,rgb>>16,(rgb>>8)&255,rgb&255);return;}
    SDL_FColor c{float((rgb>>16)&255)/255.f,float((rgb>>8)&255)/255.f,float(rgb&255)/255.f,1.f};
    constexpr int steps=12;
    SDL_Vertex v[4*(steps+1)+1];
    int indices[4*(steps+1)*3];
    v[0]={{px(x+w*.5f),py(y+h*.5f)},c,{0,0}};
    const float cx[]={x+w-r,x+w-r,x+r,x+r},cy[]={y+r,y+h-r,y+h-r,y+r};
    int k=1;
    for(int corner=0;corner<4;++corner){
        for(int j=0;j<=steps;++j){
            const float a=(-90.f+90.f*corner+90.f*j/steps)*.01745329252f;
            v[k++]={{px(cx[corner]+r*std::cos(a)),py(cy[corner]+r*std::sin(a))},c,{0,0}};
        }
    }
    for(int i=0;i<k-1;++i){indices[i*3]=0;indices[i*3+1]=i+1;indices[i*3+2]=(i+1)%(k-1)+1;}
    SDL_RenderGeometry(renderer_,nullptr,v,k,indices,3*(k-1));
}
void Platform::text(int x,int y,const std::string& value,int size,unsigned rgb,int centerWidth) {
    if(value.empty()) return;
    if(cache_.size()>384) {
        for(auto& item:cache_) SDL_DestroyTexture(item.second);
        cache_.clear();
    }
    auto& tex=cache_[std::to_string(size)+":"+value];
    if(!tex) {
        auto surface=TTF_RenderText_Blended(fonts_.at(size),value.c_str(),value.size(),SDL_Color{255,255,255,255});
        if(!surface) return;
        tex=SDL_CreateTextureFromSurface(renderer_,surface);
        SDL_DestroySurface(surface);
        if(!tex) return;
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    }
    float w,h;
    if(!SDL_GetTextureSize(tex,&w,&h)) return;
    // The texture contains high-resolution pixels, but the destination
    // stays in logical units. This avoids enlarging tiny raster glyphs.
    w/=raster_scale_; h/=raster_scale_;
    SDL_SetTextureColorMod(tex,rgb>>16,(rgb>>8)&255,rgb&255);
    if(centerWidth>4 && w>centerWidth-4) {
        const float fit=float(centerWidth-4)/w;
        w*=fit; h*=fit;
    }
    SDL_FRect dst{std::round(px(float(x)+(centerWidth?(centerWidth-w)/2:0))),
                  std::round(py(float(y)+(size-h)/2)),
                  std::max(1.f,std::round(w*view_scale_)),std::max(1.f,std::round(h*view_scale_))};
    SDL_RenderTexture(renderer_,tex,nullptr,&dst);
}

void Platform::line(int x,int y,int x2,int y2,unsigned rgb) {
    SDL_SetRenderDrawColor(renderer_,rgb>>16,(rgb>>8)&255,rgb&255,255);
    SDL_RenderLine(renderer_,std::round(px(x)),std::round(py(y)),std::round(px(x2)),std::round(py(y2)));
}

// Convex primitives rendered directly by SDL, never low-resolution sprites.
void Platform::polygon(float x,float y,float scale,unsigned rgb,std::initializer_list<std::pair<float,float>> points) {
    if(points.size()<3 || !renderer_) return;
    SDL_FColor c{float((rgb>>16)&255)/255.f,float((rgb>>8)&255)/255.f,float(rgb&255)/255.f,1.f};
    std::vector<SDL_Vertex> v;
    v.reserve(points.size());
    for(auto [vx,vy]:points) v.push_back({{px(x+vx*scale),py(y+vy*scale)},c,{0,0}});
    std::vector<int> indices;
    for(int i=1;i+1<int(v.size());++i) {indices.push_back(0);indices.push_back(i);indices.push_back(i+1);}
    SDL_RenderGeometry(renderer_,nullptr,v.data(),int(v.size()),indices.data(),int(indices.size()));
}
void Platform::ellipse(float x,float y,float rx,float ry,unsigned rgb) {
    SDL_FColor c{float((rgb>>16)&255)/255.f,float((rgb>>8)&255)/255.f,float(rgb&255)/255.f,1.f};
    constexpr int n=48;
    SDL_Vertex v[n+1];
    int indices[n*3];
    v[0]={{px(x),py(y)},c,{0,0}};
    for(int i=0;i<n;++i){
        float angle=float(i)*6.283185307f/n;
        v[i+1]={{px(x+rx*std::cos(angle)),py(y+ry*std::sin(angle))},c,{0,0}};
        indices[i*3]=0;indices[i*3+1]=i+1;indices[i*3+2]=(i+1)%n+1;
    }
    SDL_RenderGeometry(renderer_,nullptr,v,n+1,indices,n*3);
}
std::string Platform::clipboard() const {
    char* raw=SDL_GetClipboardText();
    if(!raw)return {};
    std::string text(raw);SDL_free(raw);
    if(text.size()>64)return {};
    auto first=text.find_first_not_of(" \t\r\n");
    if(first==std::string::npos)return {};
    return text.substr(first,text.find_last_not_of(" \t\r\n")-first+1);
}

void Platform::text_input(bool enabled) {
    if(enabled)SDL_StartTextInput(window_);
    else SDL_StopTextInput(window_);
}
bool Platform::draw_piece_sprite(int x,int y,bool white,int kind){
    if(!renderer_ || kind<0 || kind>5)return false;
    const int idx=(white?0:6)+kind;
    if(piece_failed_[idx])return false;
    if(!pieces_[idx]){
#ifdef _WIN32
        using Microsoft::WRL::ComPtr;
        HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        if(FAILED(init)&&init!=RPC_E_CHANGED_MODE){piece_failed_[idx]=true;return false;}
        struct CoScope{bool own;~CoScope(){if(own)CoUninitialize();}} scope{SUCCEEDED(init)};
        auto decode=[&]()->SDL_Texture* {
            ComPtr<IWICImagingFactory> factory;
            if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf()))))return nullptr;
            ComPtr<IWICStream> stream;
            const auto& blob=piece_assets::sprites[idx];
            if(FAILED(factory->CreateStream(stream.GetAddressOf())) ||
               FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(blob.data),DWORD(blob.size))))return nullptr;
            ComPtr<IWICBitmapDecoder> decoder;
            if(FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,decoder.GetAddressOf())))return nullptr;
            ComPtr<IWICBitmapFrameDecode> frame;
            if(FAILED(decoder->GetFrame(0,frame.GetAddressOf())))return nullptr;
            UINT w=0,h=0;if(FAILED(frame->GetSize(&w,&h))||w!=256||h!=256)return nullptr;
            ComPtr<IWICFormatConverter> converter;
            if(FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))||
               FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0.0,WICBitmapPaletteTypeCustom)))return nullptr;
            std::vector<unsigned char> rgba(size_t(w)*h*4);
            if(FAILED(converter->CopyPixels(nullptr,w*4,UINT(rgba.size()),rgba.data())))return nullptr;
            SDL_Surface* surf=SDL_CreateSurfaceFrom(int(w),int(h),SDL_PIXELFORMAT_RGBA32,rgba.data(),int(w*4));
            if(!surf)return nullptr;
            auto* tex=SDL_CreateTextureFromSurface(renderer_,surf);
            SDL_DestroySurface(surf);
            return tex;
        };
        pieces_[idx]=decode();
#endif
        if(!pieces_[idx]){piece_failed_[idx]=true;return false;}
        SDL_SetTextureBlendMode(pieces_[idx],SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(pieces_[idx],SDL_SCALEMODE_LINEAR);
    }
    SDL_FRect dst{std::round(px(x+3)),std::round(py(y+3)),std::round(58*view_scale_),std::round(58*view_scale_)};
    return SDL_RenderTexture(renderer_,pieces_[idx],nullptr,&dst);
}
void Platform::clear_avatar(){
    if(avatar_){SDL_DestroyTexture(avatar_);avatar_=nullptr;}
}
bool Platform::load_avatar(const std::string& path){
    SDL_Surface* surf=SDL_LoadBMP(path.c_str());
    if(!surf)return false;
    SDL_Texture* next=SDL_CreateTextureFromSurface(renderer_,surf);
    SDL_DestroySurface(surf);
    if(!next)return false;
    SDL_SetTextureScaleMode(next,SDL_SCALEMODE_LINEAR);
    clear_avatar();avatar_=next;return true;
}
bool Platform::draw_avatar_photo(int x,int y,int size){
    if(!avatar_)return false;
    float w=0,h=0;SDL_GetTextureSize(avatar_,&w,&h);
    if(w<=0||h<=0)return false;
    float edge=std::min(w,h);
    SDL_FRect crop{(w-edge)/2,(h-edge)/2,edge,edge};
    const float side=std::round(size*view_scale_);
    SDL_FRect dest{std::round((px(x)+px(x+size)-side)*.5f),std::round(py(y)),side,side};
    return SDL_RenderTexture(renderer_,avatar_,&crop,&dest);
}
std::string Platform::pick_photo(){
#ifdef _WIN32
    wchar_t name[32768]={};
    OPENFILENAMEW dlg{};dlg.lStructSize=sizeof dlg;
    dlg.hwndOwner=(HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window_),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr);
    dlg.lpstrFile=name;dlg.nMaxFile=32768;
    dlg.lpstrFilter=L"Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All files\0*.*\0\0";
    dlg.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST;
    if(GetOpenFileNameW(&dlg)){
        int n=WideCharToMultiByte(CP_UTF8,0,name,-1,nullptr,0,nullptr,nullptr);
        if(n<=1)return {};
        std::string path(n,0);
        WideCharToMultiByte(CP_UTF8,0,name,-1,path.data(),n,nullptr,nullptr);
        path.pop_back();return path;
    }
#endif
    return {};
}
bool Platform::import_avatar(const std::string& path,const std::string& output){
#ifdef _WIN32
    // WIC is included in Windows: PNG/JPEG/BMP decoding, no extra dependency.
    // Normalize and bound the pixels before persisting a local BMP copy.
    using Microsoft::WRL::ComPtr;
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(init)&&init!=RPC_E_CHANGED_MODE)return false;
    struct CoScope{bool own;~CoScope(){if(own)CoUninitialize();}} scope{SUCCEEDED(init)};
    ComPtr<IWICImagingFactory> factory;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf()))))return false;
    ComPtr<IWICBitmapDecoder> decoder;
    auto wide=std::filesystem::u8path(path).wstring();
    if(FAILED(factory->CreateDecoderFromFilename(wide.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,decoder.GetAddressOf())))return false;
    ComPtr<IWICBitmapFrameDecode> frame;
    if(FAILED(decoder->GetFrame(0,frame.GetAddressOf())))return false;
    UINT w=0,h=0;if(FAILED(frame->GetSize(&w,&h))||!w||!h||w>16000||h>16000||uint64_t(w)*h>64000000)return false;
    // Crop to the center square, then resize, so the calibration matches chat.
    UINT edge=std::min(w,h);
    WICRect crop{INT((w-edge)/2),INT((h-edge)/2),INT(edge),INT(edge)};
    ComPtr<IWICBitmapClipper> clipper;
    if(FAILED(factory->CreateBitmapClipper(clipper.GetAddressOf()))||FAILED(clipper->Initialize(frame.Get(),&crop)))return false;
    ComPtr<IWICBitmapScaler> scaler;
    const UINT pixels=std::min(edge,512u);
    if(FAILED(factory->CreateBitmapScaler(scaler.GetAddressOf()))||
       FAILED(scaler->Initialize(clipper.Get(),pixels,pixels,WICBitmapInterpolationModeFant)))return false;
    ComPtr<IWICFormatConverter> converter;
    if(FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))||
       FAILED(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0.0,WICBitmapPaletteTypeCustom)))return false;
    std::vector<unsigned char> rgba(size_t(pixels)*pixels*4);
    if(FAILED(converter->CopyPixels(nullptr,pixels*4,UINT(rgba.size()),rgba.data())))return false;
    SDL_Surface* surf=SDL_CreateSurfaceFrom(int(pixels),int(pixels),SDL_PIXELFORMAT_RGBA32,rgba.data(),int(pixels*4));
    if(!surf)return false;
    SDL_Texture* next=SDL_CreateTextureFromSurface(renderer_,surf);
    bool ok=next&&SDL_SaveBMP(surf,output.c_str());
    SDL_DestroySurface(surf);
    if(!ok){if(next)SDL_DestroyTexture(next);return false;}
    SDL_SetTextureScaleMode(next,SDL_SCALEMODE_LINEAR);clear_avatar();avatar_=next;return true;
#else
    (void)path;(void)output;return false;
#endif
}
std::string Platform::pick_pgn(bool save) {
#ifdef _WIN32
    wchar_t name[32768]={};
    OPENFILENAMEW dlg{};
    dlg.lStructSize=sizeof dlg;
    dlg.hwndOwner=(HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window_),SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr);
    dlg.lpstrFile=name;
    dlg.nMaxFile=32768;
    dlg.lpstrFilter=L"Chess games (*.pgn)\0*.pgn\0\0";
    dlg.lpstrDefExt=L"pgn";
    dlg.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(save?GetSaveFileNameW(&dlg):GetOpenFileNameW(&dlg)) {
        int n=WideCharToMultiByte(CP_UTF8,0,name,-1,nullptr,0,nullptr,nullptr);
        std::string path(n,0);
        WideCharToMultiByte(CP_UTF8,0,name,-1,path.data(),n,nullptr,nullptr);
        if(n) path.pop_back();
        return path;
    }
#endif
    return {};
}
}
