// Model and persistence: %APPDATA%\DesktopFolders\config.txt (+ .bak)
#pragma once
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
struct Item { std::wstring path, title; long long used = 0; int hid = 0; };  // hid: the desktop original was hidden, not moved
struct Group {
    int x, y; std::wstring name; std::vector<Item> items;
    int theme = -1, parent = -1; std::wstring icon; int size = 1, pinned = 0, reveal = -1, only = -1;
    COLORREF color = RGB(80, 125, 230); bool customColor = false;
};
// theme, columns, opacity, animations, auto-collapse, hotkeys, drawer, grid,
 // animation style, duration preset, animation intensity, default folder color.
#define DF_VERSION L"0.13.0"
inline int opt[24] = {1, 5, 100, 1, 1, 0x0646, 0x0648, 0, 0,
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
    folders.clear();
    for (size_t a = 4, b; (b = s.find(L'\n', a)) != s.npos; a = b + 1) {
        std::vector<std::wstring> v(1);
        for (size_t i = a; i < b; i++) if (s[i] == L'\t') v.push_back(L""); else v.back() += s[i];
        if (v[0] == L"L" && v.size() > 1) ru = v[1] == L"ru";
        if (v[0] == L"F" && v.size() > 3) folders.push_back({_wtoi(v[1].c_str()), _wtoi(v[2].c_str()), v[3], {}});
        if (v[0] == L"F" && v.size() > 6) {
            auto& g = folders.back(); g.theme = _wtoi(v[4].c_str()); g.parent = _wtoi(v[5].c_str()); g.icon = v[6];
            if (v.size() > 8) { g.size = _wtoi(v[7].c_str()) % 5; g.pinned = _wtoi(v[8].c_str()); }
            if (v.size() > 10) { g.customColor = _wtoi(v[9].c_str()) != 0; g.color = (COLORREF)wcstoul(v[10].c_str(), 0, 10); }
        }
        if (v[0] == L"O") for (size_t k = 1; k < v.size() && k <= 24; k++) opt[k - 1] = _wtoi(v[k].c_str());
        if (v[0] == L"I" && v.size() > 2 && !folders.empty()) { folders.back().items.push_back({v[1], v[2]}); if (v.size() > 3) folders.back().items.back().used = _wtoi64(v[3].c_str()); if (v.size() > 4) folders.back().items.back().hid = _wtoi(v[4].c_str()) != 0; }
    }
    for (size_t a = 4, b, k = 0; (b = s.find(L'\n', a)) != s.npos; a = b + 1) if (s[a] == L'F') {
        std::vector<std::wstring> v(1); for (size_t i = a; i < b; i++) if (s[i] == L'\t') v.push_back(L""); else v.back() += s[i];
        if (v.size() > 12 && k < folders.size()) { folders[k].reveal = _wtoi(v[11].c_str()); folders[k].only = _wtoi(v[12].c_str()); } k++;
    }
    auto lim = [](int& v, int lo, int hi) { if (v < lo || v > hi) v = lo; };  // a damaged file must not crash
    for (int k : {3, 4, 8, 13, 14, 15, 16, 17, 18, 19}) lim(opt[k], 0, 1); lim(opt[7], 0, 1); lim(opt[9], 0, 4); lim(opt[10], 0, 4); lim(opt[11], 0, 4);
    lim(opt[0], 0, 9); lim(opt[1], 3, 6); lim(opt[2], 40, 100);
    for (int i = 0; i < (int)folders.size(); i++) { auto& g = folders[i]; lim(g.theme, -1, 9); lim(g.size, 0, 4); lim(g.parent, -1, (int)folders.size() - 1); }
    for (auto& g : folders) { int a = g.parent; size_t n = 0; while (a >= 0 && n <= folders.size()) { a = folders[a].parent; n++; } if (n > folders.size()) g.parent = -1; }
    for (int j = (int)folders.size() - 1; j > 0; j--)  // an exact copy of a folder (same name, place and parent) is a leftover and is dropped
        for (int i = 0; i < j; i++) {
            auto& a = folders[i]; auto& b = folders[j]; bool kids = false; for (auto& g : folders) if (g.parent == j) kids = true;
            if (!kids && a.parent == b.parent && a.name == b.name && a.x == b.x && a.y == b.y && a.items.size() == b.items.size()) {
                folders.erase(folders.begin() + j); for (auto& g : folders) if (g.parent > j) g.parent--; Log(L"Duplicate folder removed"); break;
            }
        }
    return true;
}
inline void Save() {
    std::wstring s = std::wstring(L"DF1\nL\t") + (ru ? L"ru" : L"en") + L"\nO";
    for (int v : opt) s += L"\t" + std::to_wstring(v);
    s += L"\n";
    std::vector<int> idm(folders.size(), -1); { int n = 0; for (size_t k = 0; k < folders.size(); k++) if (folders[k].parent > -3) idm[k] = n++; }
    for (auto& f : folders) { if (f.parent <= -3) continue;
        s += L"F\t" + std::to_wstring(f.x) + L"\t" + std::to_wstring(f.y) + L"\t" + f.name + L"\t" + std::to_wstring(f.theme) + L"\t" + std::to_wstring(f.parent >= 0 ? idm[f.parent] : f.parent) + L"\t" + f.icon + L"\t" + std::to_wstring(f.size) + L"\t" + std::to_wstring(f.pinned) + L"\t" + std::to_wstring(f.customColor ? 1 : 0) + L"\t" + std::to_wstring((unsigned long long)f.color) + L"\n";
    s.pop_back(); s += L"\t" + std::to_wstring(f.reveal) + L"\t" + std::to_wstring(f.only) + L"\n";
        for (auto& i : f.items) s += L"I\t" + i.path + L"\t" + i.title + L"\t" + std::to_wstring(i.used) + L"\t" + std::to_wstring(i.hid) + L"\n";
    }
    s += L"END\n";
    std::wstring tmp = cfg + L".tmp", bak = cfg + L".bak";
    FILE* f = _wfopen(tmp.c_str(), L"wb"); if (!f) { Log(L"Save failed: cannot create file"); return; }
    bool ok = fwrite(s.data(), 2, s.size(), f) == s.size(); ok = !fclose(f) && ok;
    if (ok && !ReplaceFileW(cfg.c_str(), tmp.c_str(), bak.c_str(), 0, 0, 0)) MoveFileExW(tmp.c_str(), cfg.c_str(), MOVEFILE_REPLACE_EXISTING);
}
