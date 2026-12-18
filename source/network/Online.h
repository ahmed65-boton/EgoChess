#pragma once
#include <string>
#include <vector>
#include <cstdint>
namespace egochess {
// A low-bandwidth, direct-IP, private-network TCP session.
class Online {
public:
    enum class State { Idle, Listening, Connecting, Connected, Failed };
    ~Online();
    bool host();
    bool join(const std::string& ipv4);
    void close();
    void poll();
    bool send_line(const std::string& line);
    std::vector<std::string> take();
    State state() const { return state_; }
    const std::string& error() const { return error_; }
    bool is_host() const { return host_; }
    static constexpr unsigned short port=29888;
private:
    void fail(const std::string&);
    bool prepare();
    bool nonblock(std::uintptr_t);
    void flush();
    static constexpr std::uintptr_t invalid=~std::uintptr_t(0);
    std::uintptr_t sock_=invalid, listener_=invalid;
    State state_=State::Idle;
    bool host_=false, initialized_=false;
    std::string input_, output_, error_;
    std::vector<std::string> lines_;
};
}
