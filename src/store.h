// Model and persistence: %APPDATA%\DesktopFolders\config.txt (+ .bak)
#pragma once
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
struct Item { std::wstring path, title; long long used = 0; int hid = 0; };  // hid: the desktop original was hidden, not moved
inline std::wstring NewFolderId(){
    GUID guid{};wchar_t id[40]{};
    if(SUCCEEDED(CoCreateGuid(&guid))&&StringFromGUID2(guid,id,40))return id;
    static unsigned count=0;return std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++count);
}
struct Group {
    int x, y; std::wstring name; std::vector<Item> items;
    int theme = -1, parent = -1; std::wstring icon; int size = 1, pinned = 0, reveal = -1, only = -1;
    COLORREF color = RGB(80, 125, 230); bool customColor = false;std::wstring uid=NewFolderId();
};
// theme, columns, opacity, animations, auto-collapse, hotkeys, drawer, grid,
 // animation style, duration preset, animation intensity, default folder color.
#define DF_VERSION L"1.0.1"
inline int opt[35] = {1, 5, 100, 1, 1, 0x0646, 0x0648, 0, 0,
                      0, 2, 2, (int)RGB(80, 125, 230), 1, 1, 0};  // ..., tray icon, hide on fullscreen, counter
inline std::vector<Group> folders;
inline bool ru = true;
inline std::wstring cfg;
inline std::wstring T(const wchar_t* r, const wchar_t* e) { return ru ? r : e; }

inline std::wstring LogPath() { return cfg.substr(0, cfg.find_last_of(L'\\') + 1) + L"log.txt"; }
inline void Log(const std::wstring& m) {
    { WIN32_FILE_ATTRIBUTE_DATA a; if (GetFileAttributesExW(LogPath().c_str(), GetFileExInfoStandard, &a) && a.nFileSizeLow > 200000) MoveFileExW(LogPath().c_str(), (LogPath() + L".old").c_str(), MOVEFILE_REPLACE_EXISTING); }  // keep the log small
    FILE* f = _wfopen(LogPath().c_str(), L"ab"); if (!f) return;
    fseek(f, 0, SEEK_END); if (!ftell(f)) fwrite(L"\xFEFF", 2, 1, f);
    SYSTEMTIME t; GetLocalTime(&t); wchar_t d[32]; swprintf(d, 32, L"%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    std::wstring line = d + m + L"\r\n"; fwrite(line.data(), 2, line.size(), f); fclose(f);
}
inline bool LoadFile(const std::wstring& p) {
    FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return false;
    std::wstring s; wchar_t c; while (fread(&c, 2, 1, f) == 1) s += c; fclose(f);
    if (s.rfind(L"DF1\n", 0) || s.find(L"\nEND\n") == s.npos) return false;
    std::fill(opt+24,opt+35,0);
    folders.clear();
    for (size_t a = 4, b; (b = s.find(L'\n', a)) != s.npos; a = b + 1) {
        std::vector<std::wstring> v(1);
        for (size_t i = a; i < b; i++) if (s[i] == L'\t') v.push_back(L""); else v.back() += s[i];
        if (v[0] == L"L" && v.size() > 1) ru = v[1] == L"ru";
        if (v[0] == L"F" && v.size() > 3) folders.push_back({_wtoi(v[1].c_str()), _wtoi(v[2].c_str()), v[3], {}});
        if (v[0] == L"F" && v.size() > 6) {
            auto& g = folders.back(); g.theme = _wtoi(v[4].c_str()); g.parent = _wtoi(v[5].c_str()); g.icon = v[6];
            if(v.size()>13&&!v[13].empty()&&v[13].size()<=40&&v[13].find_first_not_of(L"{}-0123456789ABCDEFabcdef")==std::wstring::npos){
                bool duplicate=false;for(auto& old:folders)if(&old!=&g&&old.uid==v[13])duplicate=true;
                if(!duplicate)g.uid=v[13];
            }
            if (v.size() > 8) { g.size = _wtoi(v[7].c_str()) % 5; g.pinned = _wtoi(v[8].c_str()); }
            if (v.size() > 10) { g.customColor = _wtoi(v[9].c_str()) != 0; g.color = (COLORREF)wcstoul(v[10].c_str(), 0, 10); }
        }
        if (v[0] == L"O") for (size_t k = 1; k < v.size() && k <= 35; k++) opt[k - 1] = _wtoi(v[k].c_str());
        if (v[0] == L"I" && v.size() > 2 && !folders.empty()) { folders.back().items.push_back({v[1], v[2]}); if (v.size() > 3) folders.back().items.back().used = _wtoi64(v[3].c_str()); if (v.size() > 4) folders.back().items.back().hid = _wtoi(v[4].c_str()) != 0; }
    }
    for (size_t a = 4, b, k = 0; (b = s.find(L'\n', a)) != s.npos; a = b + 1) if (s[a] == L'F') {
        std::vector<std::wstring> v(1); for (size_t i = a; i < b; i++) if (s[i] == L'\t') v.push_back(L""); else v.back() += s[i];
        if (v.size() > 12 && k < folders.size()) { folders[k].reveal = _wtoi(v[11].c_str()); folders[k].only = _wtoi(v[12].c_str()); } k++;
    }
    auto lim = [](int& v, int lo, int hi) { if (v < lo || v > hi) v = lo; };  // a damaged file must not crash
    for (int k : {3, 4, 8, 13, 14, 15, 16, 17, 18, 19}) lim(opt[k], 0, 1); lim(opt[7], 0, 1); lim(opt[9], 0, 4); lim(opt[10], 0, 4); lim(opt[11], 0, 4);
    const int cap[]={3,5,4,4,4,4,16777215,16777215,16777215,1,7};
    for(int j=0;j<11;j++)lim(opt[24+j],0,cap[j]);
    lim(opt[21],0,1);lim(opt[22],0,1);lim(opt[23],0,4);lim(opt[0], 0, 9); lim(opt[1], 3, 6); lim(opt[2], 40, 100);
    for (int i = 0; i < (int)folders.size(); i++) { auto& g = folders[i]; lim(g.theme, -1, 9); lim(g.size, 0, 4); lim(g.parent, -1, (int)folders.size() - 1); }
    for (auto& g : folders) { int a = g.parent; size_t n = 0; while (a >= 0 && n <= folders.size()) { a = folders[a].parent; n++; } if (n > folders.size()) g.parent = -1; }
    return true;
}
struct Frame {
    std::vector<Group> groups;
    int options[35];
    bool language;
    std::wstring key;
    std::vector<std::wstring> hiddenPaths;
};
inline std::vector<Frame> history;
inline int cursor=-1;
inline std::wstring historyCfg;
inline bool replay=false;
inline bool baselineOnly=false;
inline void Save() {
    std::wstring s = std::wstring(L"DF1\nL\t") + (ru ? L"ru" : L"en") + L"\nO";
    for (int v : opt) s += L"\t" + std::to_wstring(v);
    s += L"\n";
    std::vector<int> idm(folders.size(), -1); { int n = 0; for (size_t k = 0; k < folders.size(); k++) if (folders[k].parent > -3) idm[k] = n++; }
    for (auto& f : folders) { if (f.parent <= -3) continue;
        s += L"F\t" + std::to_wstring(f.x) + L"\t" + std::to_wstring(f.y) + L"\t" + f.name + L"\t" + std::to_wstring(f.theme) + L"\t" + std::to_wstring(f.parent >= 0 ? idm[f.parent] : f.parent) + L"\t" + f.icon + L"\t" + std::to_wstring(f.size) + L"\t" + std::to_wstring(f.pinned) + L"\t" + std::to_wstring(f.customColor ? 1 : 0) + L"\t" + std::to_wstring((unsigned long long)f.color) + L"\n";
    s.pop_back(); s += L"\t" + std::to_wstring(f.reveal) + L"\t" + std::to_wstring(f.only) + L"\t" + f.uid + L"\n";
        for (auto& i : f.items) s += L"I\t" + i.path + L"\t" + i.title + L"\t" + std::to_wstring(i.used) + L"\t" + std::to_wstring(i.hid) + L"\n";
    }
    s += L"END\n";
    if(!baselineOnly){
    std::wstring tmp = cfg + L".tmp", bak = cfg + L".bak";
    FILE* f = _wfopen(tmp.c_str(), L"wb"); if (!f) { Log(L"Save failed: cannot create file"); return; }
    bool ok = fwrite(s.data(), 2, s.size(), f) == s.size(); ok = !fclose(f) && ok;
    if(ok&&!ReplaceFileW(cfg.c_str(),tmp.c_str(),bak.c_str(),0,0,0))
        ok=MoveFileExW(tmp.c_str(),cfg.c_str(),MOVEFILE_REPLACE_EXISTING);
    if(!ok){Log(L"Could not commit config");return;}
    }
    if(replay||historyCfg!=cfg)return;
    Frame frame{};frame.language=ru;std::copy(opt,opt+35,frame.options);
    for(auto g:folders)if(g.parent>-3){
        if(g.parent>=0)g.parent=idm[g.parent];
        for(auto& it:g.items)if(it.hid)frame.hiddenPaths.push_back(it.path);
        frame.groups.push_back(std::move(g));
    }
    std::sort(frame.hiddenPaths.begin(),frame.hiddenPaths.end());
    if(cursor>=0&&history[cursor].hiddenPaths!=frame.hiddenPaths){history.clear();cursor=-1;}
    // Ignore changes to last-launch timestamps.
    for(size_t a=0;a<s.size();){
        auto end=s.find(L'\n',a);if(end==s.npos)break;
        if(s[a]==L'I'){auto t=s.rfind(L'\t',end);auto u=s.rfind(L'\t',t-1);frame.key+=s.substr(a,u-a)+s.substr(t,end-t);}
        else frame.key+=s.substr(a,end-a);
        frame.key+=L'\n';a=end+1;
    }
    if(cursor>=0&&history[cursor].key==frame.key)return;
    history.resize(cursor+1);history.push_back(std::move(frame));
    if(history.size()>16)history.erase(history.begin());
    cursor=int(history.size())-1;
}

inline void StartHistory(){
    historyCfg=cfg;history.clear();cursor=-1;baselineOnly=true;Save();baselineOnly=false;
}
inline bool UndoStep(bool redo){
    int n=cursor+(redo?1:-1);
    if(historyCfg!=cfg||n<0||n>=int(history.size()))return false;
    auto& frame=history[n];folders=frame.groups;ru=frame.language;
    std::copy(frame.options,frame.options+35,opt);cursor=n;
    replay=true;Save();replay=false;return true;
}
