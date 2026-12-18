#include "UCIEngine.h"
#include <sstream>
#include <algorithm>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace egochess {

UCIEngine::UCIEngine() = default;

UCIEngine::~UCIEngine() { stop(); }

bool UCIEngine::start(const std::string& exe_path) {
    if (running_) return true;
    stop();
    clear_info();
    exe_path_ = exe_path;
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE out_r=nullptr, out_w=nullptr, in_r=nullptr, in_w=nullptr;
    if (!CreatePipe(&out_r, &out_w, &sa, 0)) return false;
    if (!SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0) ||
        !CreatePipe(&in_r, &in_w, &sa, 0) || !SetHandleInformation(in_w,HANDLE_FLAG_INHERIT,0)) {
        CloseHandle(out_r); CloseHandle(out_w);
        if(in_r) CloseHandle(in_r);
        if(in_w) CloseHandle(in_w);
        return false;
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in_r;
    si.hStdOutput = out_w;
    si.hStdError = out_w;

    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + std::filesystem::u8path(exe_path_).wstring() + L"\"";
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(out_r); CloseHandle(out_w); CloseHandle(in_r); CloseHandle(in_w);
        return false;
    }
    CloseHandle(out_w); CloseHandle(in_r);
    CloseHandle(pi.hThread);
    proc_handle_ = pi.hProcess;
    stdin_w_ = in_w;
    stdout_r_ = out_r;

    running_ = true;
    ready_ = false;
    stop_flag_ = false;
    worker_ = std::thread(&UCIEngine::worker_loop, this);

    // send uci
    write_line("uci");
    // wait briefly for ready (worker sets it)
    for (int i=0;i<50 && !ready_;++i) Sleep(20);
    if (!ready_) {
        write_line("isready");
        for (int i=0;i<50 && !ready_;++i) Sleep(20);
    }
    if (!ready_) { stop(); return false; }
    return true;
#else
    (void)exe_path;
    return false;
#endif
}

void UCIEngine::stop() {
    stop_flag_ = true;
    if (searching_) write_line("stop");
    write_line("quit");
#ifdef _WIN32
    if(proc_handle_ && WaitForSingleObject((HANDLE)proc_handle_,350)==WAIT_TIMEOUT)
        TerminateProcess((HANDLE)proc_handle_,1);
    if(worker_.joinable()) worker_.join();
    searching_=false;
    kill_process();
#else
    if (worker_.joinable()) worker_.join();
#endif
    running_ = false;
    ready_ = false;
}

void UCIEngine::kill_process() {
#ifdef _WIN32
    if (proc_handle_) {

        CloseHandle((HANDLE)proc_handle_);
        proc_handle_ = nullptr;
    }
    if (stdin_w_) { CloseHandle((HANDLE)stdin_w_); stdin_w_ = nullptr; }
    if (stdout_r_) { CloseHandle((HANDLE)stdout_r_); stdout_r_ = nullptr; }
#endif
}

bool UCIEngine::recover() {
    stop();
    ++restart_count_;
    return start(exe_path_);
}

void UCIEngine::write_line(const std::string& line) {
#ifdef _WIN32
    if (!stdin_w_) return;
    std::string s = line + "\n";
    DWORD written = 0;
    WriteFile((HANDLE)stdin_w_, s.data(), (DWORD)s.size(), &written, nullptr);
#else
    (void)line;
#endif
}

bool UCIEngine::read_line(std::string& out) {
#ifdef _WIN32
    if (!stdout_r_) return false;
    out.clear();
    char buf[4];
    DWORD rd = 0;
    while (true) {
        if (!ReadFile((HANDLE)stdout_r_, buf, 1, &rd, nullptr) || rd == 0) return false;
        if (buf[0] == '\n') break;
        if (buf[0] != '\r') out.push_back(buf[0]);
        if (out.size() > 4096) break;
    }
    return true;
#else
    (void)out;
    return false;
#endif
}

void UCIEngine::worker_loop() {
#ifdef _WIN32
    std::string line;
    while (!stop_flag_ && running_) {
        if (!read_line(line)) {
            // process died
            running_ = false;
            ready_ = false;
            break;
        }
        handle_line(line);
    }
#endif
}

void UCIEngine::handle_line(const std::string& line) {
    if (line == "uciok") {
        write_line("isready");
        return;
    }
    if (line == "readyok") {
        ready_ = true;
        return;
    }
    if (line.rfind("bestmove ", 0) == 0) {
        searching_ = false;
        std::string bm = line.substr(9);
        auto sp = bm.find(' ');
        if (sp != std::string::npos) bm = bm.substr(0, sp);
        {
            std::lock_guard<std::mutex> lk(info_mtx_);
            info_.bestmove = bm;
        }
        std::function<void(const std::string&)> cb;
        { std::lock_guard<std::mutex> lock(info_mtx_); cb=bestmove_cb_; }
        if (cb) cb(bm);
        return;
    }
    if (line.rfind("info ", 0) == 0) {
        parse_info(line);
    }
}

void UCIEngine::parse_info(const std::string& line) {
    std::istringstream ss(line);
    std::string tok;
    ss >> tok; // info
    EngineInfo tmp;
    {
        std::lock_guard<std::mutex> lk(info_mtx_);
        tmp = info_;
    }
    while (ss >> tok) {
        if (tok == "depth") ss >> tmp.depth;
        else if (tok == "multipv") ss >> tmp.multipv;
        else if (tok == "score") {
            std::string st; ss >> st;
            if (st == "cp") { ss >> tmp.score_cp; tmp.mate = false; }
            else if (st == "mate") { ss >> tmp.mate_in; tmp.mate = true; }
        }
        else if (tok == "pv") {
            std::string rest;
            std::getline(ss, rest);
            if (!rest.empty() && rest[0]==' ') rest.erase(0,1);
            tmp.pv = rest;
            break;
        }
    }
    std::lock_guard<std::mutex> lk(info_mtx_);
    if(tmp.multipv==1) info_ = tmp;
}

void UCIEngine::clear_info() {
    std::lock_guard<std::mutex> lk(info_mtx_);
    info_ = EngineInfo{};
}

EngineInfo UCIEngine::latest() const {
    std::lock_guard<std::mutex> lk(info_mtx_);
    return info_;
}

void UCIEngine::set_bestmove_callback(std::function<void(const std::string&)> cb) {
    std::lock_guard<std::mutex> lock(info_mtx_);
    bestmove_cb_ = std::move(cb);
}

void UCIEngine::new_game() {
    write_line("ucinewgame");
    write_line("isready");
}

void UCIEngine::set_position(const std::string& fen, const std::vector<std::string>& moves) {
    std::ostringstream os;
    if (fen.empty() || fen == "startpos") os << "position startpos";
    else os << "position fen " << fen;
    if (!moves.empty()) {
        os << " moves";
        for (auto& m : moves) os << " " << m;
    }
    write_line(os.str());
}

void UCIEngine::set_option(const std::string& name, const std::string& value) {
    write_line("setoption name " + name + " value " + value);
}

void UCIEngine::go_depth(int depth, int multipv) {
    clear_info();
    set_option("MultiPV", std::to_string(multipv));
    searching_ = true;
    write_line("go depth " + std::to_string(depth));
}

void UCIEngine::go_movetime(int ms, int multipv) {
    clear_info();
    set_option("MultiPV", std::to_string(multipv));
    searching_ = true;
    write_line("go movetime " + std::to_string(ms));
}

void UCIEngine::go_infinite(int multipv) {
    clear_info();
    set_option("MultiPV", std::to_string(multipv));
    searching_ = true;
    write_line("go infinite");
}

void UCIEngine::stop_search() {
    write_line("stop");
    searching_ = false;
}

void UCIEngine::set_strength_elo(int elo) {
    if (elo < 1320) elo = 1320;
    if (elo > 3190) elo = 3190;
    strength_elo_ = elo;
    set_option("UCI_LimitStrength", "true");
    set_option("UCI_Elo", std::to_string(elo));
    // Stockfish's UCI_LimitStrength makes UCI_Elo authoritative.
    // Do not also send a competing Skill Level setting.
}

}
