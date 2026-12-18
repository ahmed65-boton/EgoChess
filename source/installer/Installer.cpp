// EgoChess custom installer / uninstaller (Windows).
// No Inno Setup / NSIS. Installs under %LocalAppData%\Programs\EgoChess
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <wincrypt.h>
#include <algorithm>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <string>
#include <vector>
#include <fstream>
#include <iostream>
#include <filesystem>
#include <cstdio>

namespace fs = std::filesystem;

static std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}
static std::string narrow(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static std::wstring local_app_data() {
    wchar_t* p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) {
        std::wstring s(p);
        CoTaskMemFree(p);
        return s;
    }
    return L".";
}

static std::wstring install_root() {
    return local_app_data() + L"\\Programs\\EgoChess";
}

static std::wstring start_menu_dir() {
    wchar_t* p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &p))) {
        std::wstring s(p);
        CoTaskMemFree(p);
        return s + L"\\EgoChess";
    }
    return install_root() + L"\\StartMenu";
}

static std::wstring desktop_dir() {
    wchar_t* p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &p))) {
        std::wstring s(p);
        CoTaskMemFree(p);
        return s;
    }
    return L".";
}

static bool copy_file_w(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

static bool write_text(const fs::path& path, const std::string& data) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(data.data(), (std::streamsize)data.size());
    return (bool)ofs;
}

static bool create_shortcut(const std::wstring& link_path, const std::wstring& target,
                            const std::wstring& args, const std::wstring& workdir,
                            const std::wstring& desc) {
    HRESULT hr = CoInitialize(nullptr);
    bool need_uninit = SUCCEEDED(hr);
    IShellLinkW* psl = nullptr;
    hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&psl);
    if (FAILED(hr)) { if (need_uninit) CoUninitialize(); return false; }
    psl->SetPath(target.c_str());
    if (!args.empty()) psl->SetArguments(args.c_str());
    psl->SetWorkingDirectory(workdir.c_str());
    psl->SetDescription(desc.c_str());
    IPersistFile* ppf = nullptr;
    hr = psl->QueryInterface(IID_IPersistFile, (void**)&ppf);
    bool ok = false;
    if (SUCCEEDED(hr)) {
        hr = ppf->Save(link_path.c_str(), TRUE);
        ok = SUCCEEDED(hr);
        ppf->Release();
    }
    psl->Release();
    if (need_uninit) CoUninitialize();
    return ok;
}

static std::wstring exe_dir() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    fs::path p(buf);
    return p.parent_path().wstring();
}

// Files to install relative to package root (beside installer or payload/)
struct Item { const char* rel; bool required; };

static const Item kFiles[] = {
    {"SDL3.dll", true},
    {"SDL3_ttf.dll", true},
    {"licenses/SDL3-1-LICENSE.txt", true},
    {"licenses/SDL3_ttf-1-LICENSE.txt", true},
    {"EgoChess.exe", true},
    {"stockfish.exe", false},
    {"data/good_responses.json", true},
    {"data/bad_responses.json", true},
    {"licenses/STOCKFISH_GPLv3_NOTICE.txt", true},
    {"licenses/GPLv3.txt", true},
    {"licenses/EGOCHESS_LICENSE.txt", true},
};

static std::string sha256(const fs::path& path) {
    std::ifstream file(path,std::ios::binary);
    HCRYPTPROV provider=0;
    HCRYPTHASH hash=0;
    if(!file || !CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)) return {};
    bool ok=CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)!=0;
    char buf[32768];
    while(ok && file) {
        file.read(buf,sizeof buf);
        if(file.gcount()) ok=CryptHashData(hash,(const BYTE*)buf,(DWORD)file.gcount(),0)!=0;
    }
    BYTE bytes[32];
    DWORD count=32;
    std::string result;
    if(ok && file.eof() && CryptGetHashParam(hash,HP_HASHVAL,bytes,&count,0) && count==32) {
        const char* digits="0123456789abcdef";
        for(auto c:bytes) {result+=digits[c>>4];result+=digits[c&15];}
    }
    if(hash) CryptDestroyHash(hash);
    CryptReleaseContext(provider,0);
    return result;
}

static int do_install(bool desktop_shortcut) {
    std::wstring root = install_root();
    std::wstring src_root = exe_dir();
    // Prefer payload subfolder if present
    if (fs::exists(fs::path(src_root) / "payload"))
        src_root = (fs::path(src_root) / "payload").wstring();

    std::error_code ec;
    fs::create_directories(root, ec);
    fs::create_directories(fs::path(root) / "data", ec);
    fs::create_directories(fs::path(root) / "licenses", ec);

    std::vector<std::string> manifest;
    for (auto& it : kFiles) {
        fs::path from = fs::path(src_root) / it.rel;
        fs::path to = fs::path(root) / it.rel;
        if (!fs::exists(from)) {
            if (it.required) {
                std::wcerr << L"Missing required: " << from.wstring() << L"\n";
                return 2;
            }
            std::wcout << L"Skip optional: " << from.wstring() << L"\n";
            continue;
        }
        if (!copy_file_w(from, to)) {
            std::wcerr << L"Copy failed: " << from.wstring() << L"\n";
            return 3;
        }
        manifest.push_back(it.rel);
        std::wcout << L"Installed " << to.wstring() << L"\n";
    }

    // Uninstaller copy
    {
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(nullptr, self, MAX_PATH);
        fs::path und = fs::path(root) / "Uninstall.exe";
        if(!copy_file_w(self, und)) return 3;
        manifest.push_back("Uninstall.exe");
    }

    if(fs::exists(fs::path(src_root)/"stockfish.exe")) {
        auto digest=sha256(fs::path(src_root)/"stockfish.exe");
        if(digest.empty() || digest!=sha256(fs::path(root)/"stockfish.exe") ||
           !write_text(fs::path(root)/"stockfish.sha256",digest)) return 3;
        manifest.push_back("stockfish.sha256");
        fs::remove(fs::path(root)/"STOCKFISH_MISSING.txt",ec);
    }
    // Write manifest
    {
        std::string man;
        for (auto& m : manifest) man += m + "\n";
        if(!write_text(fs::path(root) / "install.manifest", man)) return 3;
    }

    // Shortcuts
    std::wstring sm = start_menu_dir();
    fs::create_directories(sm, ec);
    std::wstring target = root + L"\\EgoChess.exe";
    create_shortcut(sm + L"\\EgoChess.lnk", target, L"", root, L"EgoChess");
    create_shortcut(sm + L"\\Uninstall EgoChess.lnk", root + L"\\Uninstall.exe", L"/uninstall", root, L"Uninstall EgoChess");
    if (desktop_shortcut) {
        create_shortcut(desktop_dir() + L"\\EgoChess.lnk", target, L"", root, L"EgoChess");
    }

    // Registry uninstall key (per-user)
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\EgoChess",
        0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
        auto set = [&](const wchar_t* name, const std::wstring& val) {
            RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)val.c_str(), (DWORD)((val.size()+1)*sizeof(wchar_t)));
        };
        set(L"DisplayName", L"EgoChess");
        set(L"InstallLocation", root);
        set(L"UninstallString", L"\"" + root + L"\\Uninstall.exe\" /uninstall");
        set(L"Publisher", L"EgoChess");
        set(L"DisplayVersion", L"0.13.1");
        DWORD major = 0;
        RegSetValueExW(key, L"NoModify", 0, REG_DWORD, (const BYTE*)&major, sizeof(major));
        RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, (const BYTE*)&major, sizeof(major));
        RegCloseKey(key);
    }

    // Stockfish presence notice
    if (!fs::exists(fs::path(root) / "stockfish.exe")) {
        write_text(fs::path(root) / "STOCKFISH_MISSING.txt",
            "stockfish.exe was not packaged. Place an official Stockfish Windows binary here.\n"
            "See licenses/STOCKFISH_GPLv3_NOTICE.txt for GPLv3 obligations.\n");
    }

    std::wcout << L"Install complete: " << root << L"\n";
    return 0;
}

static int do_uninstall() {
    std::wstring root = install_root();
    // Read manifest if present
    std::vector<std::string> files;
    {
        std::ifstream ifs(fs::path(root) / "install.manifest");
        std::string line;
        while (std::getline(ifs, line)) {
            if (!line.empty() && line.back()=='\r') line.pop_back();
            if (!line.empty()) files.push_back(line);
        }
    }
    if (files.empty()) {
        // fallback list
        for (auto& it : kFiles) files.push_back(it.rel);
        files.push_back("install.manifest");
        files.push_back("Uninstall.exe");
        files.push_back("STOCKFISH_MISSING.txt");
    }

    files.push_back("install.manifest");
    files.push_back("STOCKFISH_MISSING.txt");
    files.push_back("stockfish.sha256");
    for (auto& rel : files) {
        bool known=rel=="install.manifest" || rel=="Uninstall.exe" ||
                   rel=="STOCKFISH_MISSING.txt" || rel=="stockfish.sha256";
        for(auto& item:kFiles) if(rel==item.rel) known=true;
        if(!known) continue;
        std::error_code ec;
        fs::remove(fs::path(root) / rel, ec);
        std::wcout << L"Removed " << (fs::path(root) / rel).wstring() << L"\n";
    }
    // remove empty dirs
    std::error_code ec;
    fs::remove(fs::path(root) / "data", ec);
    fs::remove(fs::path(root) / "licenses", ec);

    // Shortcuts
    fs::remove(start_menu_dir() + L"\\EgoChess.lnk", ec);
    fs::remove(start_menu_dir() + L"\\Uninstall EgoChess.lnk", ec);
    fs::remove(start_menu_dir(), ec);
    fs::remove(desktop_dir() + L"\\EgoChess.lnk", ec);

    // Do NOT delete user saves/settings under LocalAppData\EgoChess (non-Programs)

    // Registry
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\EgoChess");

    // try remove install root (may fail if Uninstall.exe locked — schedule best-effort)
    fs::remove(root, ec);
    if (ec) {
        // move Uninstall.exe out and delete rest
        std::wcout << L"Note: install folder may remain until reboot if locked.\n";
    }
    std::wcout << L"Uninstall complete.\n";
    return 0;
}

static int do_verify() {
    std::wstring root = install_root();
    int missing = 0;
    for (auto& it : kFiles) {
        if (!it.required) continue;
        if (!fs::exists(fs::path(root) / it.rel)) {
            std::wcout << L"MISSING " << widen(it.rel) << L"\n";
            ++missing;
        } else {
            std::wcout << L"OK " << widen(it.rel) << L"\n";
        }
    }
    bool sf = fs::exists(fs::path(root) / "stockfish.exe");
    std::wcout << (sf ? L"OK stockfish.exe\n" : L"WARN stockfish.exe not present\n");
    auto checksum=fs::path(root)/"stockfish.sha256";
    if(fs::exists(checksum)) {
        std::ifstream input(checksum);
        std::string expected;
        input>>expected;
        if(expected.size()!=64 || expected!=sha256(fs::path(root)/"stockfish.exe")) {
            std::wcerr<<L"Stockfish SHA-256 mismatch\n"; ++missing;
        } else std::wcout<<L"Stockfish SHA-256 matches installation\n";
    }
    bool notice = fs::exists(fs::path(root) / "licenses" / "STOCKFISH_GPLv3_NOTICE.txt");
    std::wcout << (notice ? L"OK GPLv3 notice\n" : L"MISSING GPLv3 notice\n");
    if (!notice) ++missing;
    return missing ? 4 : 0;
}

int wmain(int argc, wchar_t** argv) {
    bool uninstall = false, verify = false, desktop = true;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"/uninstall" || a == L"--uninstall") uninstall = true;
        else if (a == L"/verify" || a == L"--verify") verify = true;
        else if (a == L"/nodesktop") desktop = false;
    }
    if (uninstall) return do_uninstall();
    if (verify) return do_verify();
    return do_install(desktop);
}

#else
// Non-Windows stub so the target can exist in multi-config CI
#include <iostream>
int main() {
    std::cerr << "EgoChess installer is Windows-only.\n";
    return 1;
}
#endif
