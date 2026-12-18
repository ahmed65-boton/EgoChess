#pragma once
#include <string>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <cmath>

namespace egochess {
struct EvilProfile {
    std::string name, image; // image is a local, normalized BMP filename
    float x1=.36f,y1=.43f,x2=.64f,y2=.43f;
    static bool valid_name(const std::string& n){
        if(n.empty()||n.size()>48||n.find_first_not_of(' ')==std::string::npos)return false;
        for(unsigned char c:n)if(c<32||c==127)return false;
        return true;
    }
    static bool valid_image(const std::string& n){
        if(n.empty())return true;
        if(n.size()<12||n.size()>60||!n.starts_with("avatar-")||!n.ends_with(".bmp"))return false;
        for(std::size_t i=7;i<n.size()-4;++i)if(n[i]<'0'||n[i]>'9')return false;
        return true;
    }
    bool valid() const {
        auto eye=[](float x){return std::isfinite(x)&&x>=0.f&&x<=1.f;};
        return valid_name(name)&&valid_image(image)&&eye(x1)&&eye(y1)&&eye(x2)&&eye(y2);
    }
    bool load(const std::filesystem::path& dir) {
        std::ifstream f(dir/"evil-profile.txt",std::ios::binary);
        EvilProfile next;
        std::string marker;int ver=0;
        if(!(f>>marker>>ver)||marker!="EGO_PROFILE"||ver!=1)return false;
        if(!(f>>std::quoted(next.name)>>std::quoted(next.image)>>next.x1>>next.y1>>next.x2>>next.y2)||!next.valid())return false;
        *this=next;return true;
    }
    bool save(const std::filesystem::path& dir) const {
        if(!valid())return false;
        std::error_code ec;
        std::filesystem::create_directories(dir,ec);
        if(ec)return false;
        auto tmp=dir/"evil-profile.tmp";
        {std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
        if(!f)return false;
        f<<"EGO_PROFILE 1\n"<<std::quoted(name)<<"\n"<<std::quoted(image)<<"\n"
         <<std::setprecision(8)<<x1<<" "<<y1<<" "<<x2<<" "<<y2<<"\n";
        f.close();if(!f)return false;}
        std::filesystem::rename(tmp,dir/"evil-profile.txt",ec);
        if(ec){std::filesystem::remove(tmp,ec);return false;}
        return true;
    }
};
}
