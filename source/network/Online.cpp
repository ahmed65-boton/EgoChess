#include "Online.h"
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
using NativeSocket=SOCKET;
static int net_error(){return WSAGetLastError();}
static bool wouldblock(int e){return e==WSAEWOULDBLOCK||e==WSAEINPROGRESS||e==WSAEALREADY;}
static void close_socket(NativeSocket s){closesocket(s);}
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
using NativeSocket=int;
static int net_error(){return errno;}
static bool wouldblock(int e){return e==EWOULDBLOCK||e==EAGAIN||e==EINPROGRESS||e==EALREADY;}
static void close_socket(NativeSocket s){::close(s);}
#endif
namespace egochess {
static NativeSocket native(std::uintptr_t s){return static_cast<NativeSocket>(s);}
Online::~Online(){close();}
bool Online::prepare(){
    close();
#ifdef _WIN32
    WSADATA w{};
    if(WSAStartup(MAKEWORD(2,2),&w)!=0){fail("Winsock initialization failed");return false;}
#endif
    initialized_=true;
    return true;
}
void Online::close(){
    if(sock_!=invalid) close_socket(native(sock_));
    if(listener_!=invalid) close_socket(native(listener_));
    sock_=listener_=invalid;
#ifdef _WIN32
    if(initialized_) WSACleanup();
#endif
    initialized_=false;
    state_=State::Idle;
    input_.clear(); output_.clear(); lines_.clear();error_.clear();
}
void Online::fail(const std::string& message){
    // Keep already-received complete lines (e.g. final move) until take().
    auto completed=std::move(lines_);
    close();
    lines_=std::move(completed);
    state_=State::Failed;error_=message;
}
bool Online::nonblock(std::uintptr_t s){
#ifdef _WIN32
    u_long mode=1;
    return ioctlsocket(native(s),FIONBIO,&mode)==0;
#else
    return fcntl(native(s),F_SETFL,O_NONBLOCK)==0;
#endif
}
bool Online::host(){
    if(!prepare()) return false;
    host_=true;
    listener_=static_cast<std::uintptr_t>(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));
    if(listener_==invalid || !nonblock(listener_)){fail("Could not create listener");return false;}
#ifdef _WIN32
    BOOL yes=TRUE;
    setsockopt(native(listener_),SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<char*>(&yes),sizeof yes);
#endif
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_ANY);
    if(::bind(native(listener_),reinterpret_cast<sockaddr*>(&a),sizeof a)!=0||::listen(native(listener_),1)!=0){
        fail("Could not listen on TCP 29888");return false;
    }
    state_=State::Listening;return true;
}
bool Online::join(const std::string& ipv4){
    if(!prepare()) return false;
    host_=false;
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);
    if(inet_pton(AF_INET,ipv4.c_str(),&a.sin_addr)!=1){fail("Enter a valid IPv4 address");return false;}
    sock_=static_cast<std::uintptr_t>(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP));
    if(sock_==invalid||!nonblock(sock_)){fail("Could not create socket");return false;}
    int r=::connect(native(sock_),reinterpret_cast<sockaddr*>(&a),sizeof a);
    if(r==0) state_=State::Connected;
    else if(wouldblock(net_error())) state_=State::Connecting;
    else {fail("Connection failed");return false;}
    return true;
}
bool Online::send_line(const std::string& line){
    if(state_!=State::Connected||line.size()>120||line.find_first_of("\r\n")!=std::string::npos||output_.size()>4096)return false;
    output_+=line+"\n";flush();return state_==State::Connected;
}
void Online::flush(){
    if(state_!=State::Connected||output_.empty())return;
#ifdef _WIN32
    int n=::send(native(sock_),output_.data(),static_cast<int>(output_.size()),0);
#else
    int n=::send(native(sock_),output_.data(),output_.size(),MSG_NOSIGNAL);
#endif
    if(n>0)output_.erase(0,n);
    else if(n==0||!wouldblock(net_error()))fail("Connection lost");
}
void Online::poll(){
    if(state_==State::Listening){
        NativeSocket s=::accept(native(listener_),nullptr,nullptr);
        if(static_cast<std::uintptr_t>(s)!=invalid){
            sock_=static_cast<std::uintptr_t>(s);
            close_socket(native(listener_));listener_=invalid;
            if(!nonblock(sock_)){fail("Socket setup failed");return;}
            state_=State::Connected;
        }else if(!wouldblock(net_error())){fail("Could not accept connection");return;}
    }
    if(state_==State::Connecting){
        fd_set write,except;FD_ZERO(&write);FD_ZERO(&except);FD_SET(native(sock_),&write);FD_SET(native(sock_),&except);
        timeval t{};
#ifdef _WIN32
        int ready=select(0,nullptr,&write,&except,&t);
        int len=sizeof(int);
#else
        int ready=select(native(sock_)+1,nullptr,&write,&except,&t);
        socklen_t len=sizeof(int);
#endif
        if(ready<0){fail("Connection failed");return;}
        if(ready>0){
            int err=0;
            if(getsockopt(native(sock_),SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&err),&len)!=0||err){fail("Connection refused or unreachable");return;}
            state_=State::Connected;
        }
    }
    if(state_!=State::Connected)return;
    flush();
    if(state_!=State::Connected)return;
    char buf[1024];
    for(int i=0;i<8;++i){
        int n=::recv(native(sock_),buf,sizeof buf,0);
        if(n==0){fail("Peer disconnected");return;}
        if(n<0){if(!wouldblock(net_error()))fail("Connection lost");return;}
        input_.append(buf,n);
        std::size_t pos;
        while((pos=input_.find('\n'))!=std::string::npos){
            if(pos>120||lines_.size()>=32){fail("Invalid protocol message");return;}
            auto line=input_.substr(0,pos);input_.erase(0,pos+1);
            if(line.find_first_of("\r\0",0,2)!=std::string::npos){fail("Invalid protocol message");return;}
            lines_.push_back(std::move(line));
        }
        if(input_.size()>120){fail("Invalid protocol message");return;}
    }
}
std::vector<std::string> Online::take(){auto copy=std::move(lines_);lines_.clear();return copy;}
}
