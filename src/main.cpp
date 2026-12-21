#include <windows.h>
#include <psapi.h>
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <commdlg.h>
#include <commoncontrols.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <memory>
#include <winhttp.h>
#include <urlmon.h>
#include <ctime>
#include <map>
#include <cmath>
#include <cwchar>
using std::min; using std::max;
#include <gdiplus.h>
#include "data.h"
#include "store.h"
#include "dock.h"
using namespace Gdiplus;
static const GUID IID_ImgList = {0x46EB5926, 0x582E, 0x4017, {0x9F, 0xDF, 0xE8, 0x99, 0x8D, 0xAA, 0x09, 0x50}};

static HWND mainWnd, panel; static std::vector<HWND> tiles;
static int open_ = -1; static float dpi = 1; static UINT taskbarMsg;
static std::map<std::wstring, HICON> icons;
static std::vector<int> selectedFolders; static int selectionAnchor = -1;
static HHOOK desktopMouseHook = nullptr;
static HWND marqueeWnd = nullptr;
static bool marqueeActive = false, marqueeMoved = false, marqueeCtrl = false, marqueeDrawn = false;
static POINT marqueeStart{}, marqueeCurrent{};
static bool IsFolderSelected(int i) { return std::find(selectedFolders.begin(), selectedFolders.end(), i) != selectedFolders.end(); }
static int S(int v) { return int(v * dpi); }
struct Ref { int g, i; }; static std::vector<Ref> view; static std::wstring query;
static RECT anchor; static POINT at; static int step, dir; static HBITMAP snap; static RECT snapArea; static bool hidden;
static int cols = 5, side, viewOffset = 0, visibleRows = 1; static SIZE full; static HDC pdc; static HBITMAP pbmp; static void* pbits;
static int pressed = -1; static int hov = -1, ldir, hold; static float lvl; static int profile;
static bool fullscr; static HMONITOR fullMon = 0;
static int editGroup = -1, editItem = -1; static std::wstring editText; static bool editAll = false;  // inline editing is drawn by the panel itself
static int hoverZone = -1;
static bool Dock() { return opt[7] == 1 && anchor.right > anchor.left; }
static int dockCell = 72, dockPad = 0; static float panelScale = 1.f; static bool dockBack = false;
struct PanelState { HWND panel = 0; int open_ = -1; std::vector<Ref> view; std::wstring query; RECT anchor{}; POINT at{}; int step = 0, dir = 0; HBITMAP snap = 0; RECT snapArea{};
    int hoverZone = -1; int cols = 5, side = -1, viewOffset = 0, visibleRows = 1; SIZE full{}; HDC pdc = 0; HBITMAP pbmp = 0; void* pbits = 0; int dockCell = 72, dockPad = 0; float panelScale = 1.f; bool dockBack = false; };
#define PANEL_VARS(X) X(panel) X(open_) X(view) X(query) X(anchor) X(at) X(step) X(dir) X(snap) X(snapArea) X(cols) X(side) X(viewOffset) X(visibleRows) X(full) X(pdc) X(pbmp) X(pbits) X(dockCell) X(dockPad) X(panelScale) X(dockBack) X(hoverZone)
static std::vector<PanelState> slots(1); static int curSlot = 0;
static void Select(int n) {  // the globals always mirror the selected panel
    if (n == curSlot || n < 0 || n >= (int)slots.size()) return; PanelState& a = slots[curSlot]; PanelState& b = slots[n];
#define SAVE_(x) a.x = x;
#define LOAD_(x) x = b.x;
    PANEL_VARS(SAVE_) PANEL_VARS(LOAD_) curSlot = n;
}
static HWND PanelOf(int k) { return k == curSlot ? panel : slots[k].panel; }
static float Scale(int n) { const float k[] = {.75f, 1, 1.25f, 1.5f, 1}; return k[n]; }
static bool Rev(const Group& g) { return g.reveal < 0 ? opt[16] != 0 : g.reveal != 0; }
static int Sz(const Group& g) { return (g.only < 0 ? opt[17] : g.only) ? 4 : g.size; }
static COLORREF FolderPreviewColor(const Group& g) {
    int th = g.theme < 0 ? opt[0] : g.theme;
    static const COLORREF palette[] = {
        RGB(60, 90, 140), RGB(55, 55, 125), RGB(40, 40, 48), RGB(48, 52, 64),
        RGB(70, 40, 110), RGB(60, 101, 160), RGB(225, 235, 245), RGB(58, 147, 255),
        RGB(150, 185, 220), RGB(58, 58, 64)
    };
    if (th < 0 || th > 9) return (COLORREF)opt[12];
    if (g.customColor) return g.color;
    if ((COLORREF)opt[12] != RGB(80, 125, 230)) return (COLORREF)opt[12];
    if (th == 0) return (COLORREF)opt[12];
    return palette[th];
}
static SIZE TileSize(int n) { float k = Scale(n); return n == 4 ? SIZE{S(76), S(92)} : SIZE{int(S(116) * k), int(S(128) * k)}; }
static int CW = 96, CH = 96, HEAD = 52;
struct Icon { HICON h = 0; Bitmap* b = 0; operator bool() const { return h || b; } };

static HICON BigIcon(const wchar_t* file, int idx) {  // best real image of the file, up to 256 px
    HICON h = 0; UINT id = 0; return PrivateExtractIconsW(file, idx, 256, 256, &h, &id, 1, 0) == 1 ? h : 0;
}
static HICON IconHandle(const std::wstring& p) {
    auto it = icons.find(p); if (it != icons.end()) return it->second;
    HICON h = nullptr;

    if(p.size()>4&&!_wcsicmp(p.c_str()+p.size()-4,L".url")){
        wchar_t raw[MAX_PATH]{},icon[MAX_PATH]{};
        if(GetPrivateProfileStringW(L"InternetShortcut",L"IconFile",L"",raw,MAX_PATH,p.c_str())){
            ExpandEnvironmentStringsW(raw,icon,MAX_PATH);
            if(icon[1]==L':'&&GetDriveTypeW(std::wstring(icon,3).c_str())==DRIVE_FIXED)
                h=BigIcon(icon,(int)GetPrivateProfileIntW(L"InternetShortcut",L"IconIndex",0,p.c_str()));
        }
    }
    // Resolve a .lnk's explicit icon location first. Some shortcuts use an icon
    // stored in a different EXE/DLL and must not be represented by the generic
    // shortcut/file-type icon.
    if (p.size() >= 4 && !_wcsicmp(p.c_str() + p.size() - 4, L".lnk")) {
        IShellLinkW* link = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_IShellLinkW, (void**)&link))) {
            IPersistFile* persist = nullptr;
            if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void**)&persist))) {
                if (SUCCEEDED(persist->Load(p.c_str(), STGM_READ))) {
                    wchar_t iconPath[MAX_PATH] = L""; int iconIndex = 0;
                    if (SUCCEEDED(link->GetIconLocation(iconPath, MAX_PATH, &iconIndex)) && iconPath[0]) {
                        wchar_t expanded[MAX_PATH] = L"";
                        ExpandEnvironmentStringsW(iconPath, expanded, MAX_PATH);
                        // Relative icon paths are relative to the shortcut, not the process CWD.
                        if (expanded[0] && expanded[1] != L':' && expanded[0] != L'\\' &&
                            !(expanded[0] == L'\\' && expanded[1] == L'\\')) {
                            std::wstring shortcut(p);
                            size_t slash = shortcut.find_last_of(L"\\/");
                            std::wstring base = slash == std::wstring::npos ? L"" : shortcut.substr(0, slash + 1);
                            std::wstring combined = base + expanded;
                            if (combined.size() < MAX_PATH) wcscpy_s(expanded, MAX_PATH, combined.c_str());
                        }
                        HICON large = nullptr;
                        // ExtractIconEx accepts signed indices, including negative resource IDs.
                        // PrivateExtractIcons takes an unsigned index and can misread negative IDs.
                        if (iconIndex >= 0 && (large = BigIcon(expanded, iconIndex)) != nullptr) h = large;
                        else if (ExtractIconExW(expanded, iconIndex, &large, nullptr, 1) && large) h = large;
                        else if (large) { DestroyIcon(large); large = nullptr; }
                    }
                    if (!h) {
                        // Resolve relative targets and environment variables before asking the shell.
                        link->Resolve(nullptr, SLR_NO_UI | SLR_NOSEARCH | SLR_NOTRACK);
                        wchar_t target[MAX_PATH] = L""; WIN32_FIND_DATAW fd{};
                        if (SUCCEEDED(link->GetPath(target, MAX_PATH, &fd, 0)) && target[0]) {
                            wchar_t expandedTarget[MAX_PATH] = L"";
                            ExpandEnvironmentStringsW(target, expandedTarget, MAX_PATH);
                            SHFILEINFOW fi{};
                            if ((h = BigIcon(expandedTarget, 0)) == nullptr && SHGetFileInfoW(expandedTarget, 0, &fi, sizeof fi, SHGFI_ICON | SHGFI_LARGEICON)) h = fi.hIcon;
                        }
                    }
                }
                persist->Release();
            }
            link->Release();
        }
    }

    // Ask the Windows shell for its highest-resolution image-list icon (256px),
    // then fall back to the extra-large list and finally a normal large icon.
    SHFILEINFOW fi{}; IImageList* list = nullptr;
    if (!h) { size_t d = p.rfind(L'.'); if (d != p.npos && (!_wcsicmp(p.c_str() + d, L".exe") || !_wcsicmp(p.c_str() + d, L".ico") || !_wcsicmp(p.c_str() + d, L".dll"))) h = BigIcon(p.c_str(), 0); }
    if (!h && SHGetFileInfoW(p.c_str(), 0, &fi, sizeof fi, SHGFI_SYSICONINDEX)) {
        if (SUCCEEDED(SHGetImageList(SHIL_JUMBO, IID_ImgList, (void**)&list))) {
            if (FAILED(list->GetIcon(fi.iIcon, ILD_TRANSPARENT, &h))) h = nullptr;
            list->Release(); list = nullptr;
        }
        if (!h && SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, IID_ImgList, (void**)&list))) {
            if (FAILED(list->GetIcon(fi.iIcon, ILD_TRANSPARENT, &h))) h = nullptr;
            list->Release(); list = nullptr;
        }
    }
    if (!h && SHGetFileInfoW(p.c_str(), 0, &fi, sizeof fi, SHGFI_ICON | SHGFI_LARGEICON)) h = fi.hIcon;
    if (h) icons[p] = h;
    return h;
}
static Bitmap* IconBitmap(HICON h) {  // alpha icons become premultiplied bitmaps of at most 128 px
    ICONINFO ii{}; if (!GetIconInfo(h, &ii)) return 0; Bitmap* result = 0; BITMAP bm{};
    if (ii.hbmColor && GetObject(ii.hbmColor, sizeof bm, &bm) && bm.bmBitsPixel == 32 && bm.bmWidth > 0 && bm.bmHeight > 0) {
        int w = bm.bmWidth, ht = bm.bmHeight; std::vector<BYTE> px((size_t)w * ht * 4); BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -ht, 1, 32, BI_RGB};
        HDC sc = GetDC(0); GetDIBits(sc, ii.hbmColor, 0, ht, px.data(), &bi, DIB_RGB_COLORS); ReleaseDC(0, sc);
        bool alpha = false; for (size_t q = 3; q < px.size(); q += 4) if (px[q]) { alpha = true; break; }
        if (alpha) {
            for (size_t q = 0; q < px.size(); q += 4) { BYTE a = px[q + 3]; px[q] = BYTE(px[q] * a / 255); px[q + 1] = BYTE(px[q + 1] * a / 255); px[q + 2] = BYTE(px[q + 2] * a / 255); }
            Bitmap big(w, ht, w * 4, PixelFormat32bppPARGB, px.data()); int t = min(128, max(w, ht));
            result = new Bitmap(t, t, PixelFormat32bppPARGB); Graphics gr(result); gr.SetCompositingMode(CompositingModeSourceCopy);
            gr.SetInterpolationMode(InterpolationModeHighQualityBicubic); gr.SetPixelOffsetMode(PixelOffsetModeHalf); gr.DrawImage(&big, Rect(0, 0, t, t), 0, 0, w, ht, UnitPixel);
        }
    }
    if (ii.hbmColor) DeleteObject(ii.hbmColor); if (ii.hbmMask) DeleteObject(ii.hbmMask); return result;
}
static bool PathAlive(const std::wstring& p) {  // cached for a few seconds; network paths and URLs count as present
    static std::map<std::wstring, std::pair<ULONGLONG, bool>> seen; ULONGLONG now = GetTickCount64(); auto it = seen.find(p);
    if (it != seen.end() && now - it->second.first < 8000) return it->second.second;
    bool ok = p.rfind(L"\\\\", 0) == 0 || p.find(L"://") != p.npos || GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
    seen[p] = {now, ok}; return ok;
}
static ULONGLONG iconDeadline = 0; static bool iconsPending = false;  // while set, slow icon loads are postponed to a timer
static std::map<std::wstring, Icon> cache;
static double processCpu=0;
static void CpuSample(){
    static ULONGLONG wall=0,previous=0;
    FILETIME start,stop,kernel,user;
    if(!GetProcessTimes(GetCurrentProcess(),&start,&stop,&kernel,&user))return;
    auto ticks=[](FILETIME f)->ULONGLONG{return (ULONGLONG(f.dwHighDateTime)<<32)|f.dwLowDateTime;};
    ULONGLONG now=GetTickCount64(),current=ticks(kernel)+ticks(user);
    if(wall&&now>wall)processCpu=(current-previous)*0.01/(now-wall)/max(1u,(unsigned)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    wall=now;previous=current;
}
static void TrimIcons(size_t limit){
    while(cache.size()>limit){
        auto it=cache.begin();delete it->second.b;
        if(it->second.h)DestroyIcon(it->second.h);
        icons.erase(it->first);cache.erase(it);
    }
}
static Icon IconFor(const std::wstring& p) {
     auto it = cache.find(p); if (it != cache.end()) return it->second;
    if (iconDeadline && GetTickCount64() > iconDeadline) { iconsPending = true; return Icon{}; }
    Icon r; r.h = IconHandle(p); if (r.h) r.b = IconBitmap(r.h); cache[p] = r; return r;
}
static HFONT UiFont() {
    static HFONT f = CreateFontW(-int(std::lround(13*dpi)), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); return f;
}
static void DarkTitle(HWND w) { DWORD round = 2; DwmSetWindowAttribute(w, 33, &round, sizeof round); BOOL on = 1; DwmSetWindowAttribute(w, 20, &on, sizeof on); }
#include "style.h"
#include "winui.h"
// Files dragged from the desktop are really moved to Documents\Desktop Folders, and moved back on removal.
static std::wstring Dir(int id) { wchar_t p[MAX_PATH] = L""; SHGetFolderPathW(0, id, 0, 0, p); return p; }
static std::wstring Storage() { return Dir(CSIDL_PERSONAL) + L"\\Desktop Folders"; }
static bool In(const std::wstring& p, const std::wstring& dir) { return !lstrcmpiW(p.substr(0, p.find_last_of(L'\\')).c_str(), dir.c_str()); }
static ULONGLONG quietUntil = 0;
static std::wstring MoveInto(const std::wstring& from, const std::wstring& dir) {
    std::wstring n = from.substr(from.find_last_of(L'\\') + 1), ext; size_t d = n.rfind(L'.');
    if (d != n.npos && d > 0) { ext = n.substr(d); n.resize(d); }
    std::wstring to = dir + L"\\" + n + ext;
    for (int k = 2; GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES; k++) to = dir + L"\\" + n + L" (" + std::to_wstring(k) + L")" + ext;
    quietUntil = GetTickCount64() + 4000;
    std::wstring a = from + L'\0', b = to + L'\0';
    SHFILEOPSTRUCTW op{}; op.hwnd = mainWnd; op.wFunc = FO_MOVE; op.pFrom = a.c_str(); op.pTo = b.c_str(); op.fFlags = FOF_NOCONFIRMMKDIR;
    if (SHFileOperationW(&op) || op.fAnyOperationsAborted || GetFileAttributesW(to.c_str()) == INVALID_FILE_ATTRIBUTES) { Log(L"Move failed: " + from); return from; }
    return to;
}
// Items taken from the desktop keep their file where it is; only the Hidden attribute is set (and cleared again on release).
// This never touches cloud-synced folders, is instant and cannot lose data. Older items that were moved to Documents are still restored.
static bool Journal(const std::wstring& p,bool hide){
    auto name=cfg+L".visibility"; FILE* f=_wfopen(name.c_str(),L"ab");if(!f)return false;
    auto line=(hide?L"+":L"-")+p+L"\n";bool ok=fwrite(line.data(),2,line.size(),f)==line.size();
    return !fclose(f)&&ok;
}
static bool Release(Item& it) {
    if (it.hid) {
        DWORD a = GetFileAttributesW(it.path.c_str());
        if(a==INVALID_FILE_ATTRIBUTES){auto e=GetLastError();if(e!=ERROR_FILE_NOT_FOUND&&e!=ERROR_PATH_NOT_FOUND)return false;}
        else if((a&FILE_ATTRIBUTE_HIDDEN)&&!SetFileAttributesW(it.path.c_str(), (a & ~FILE_ATTRIBUTE_HIDDEN)?(a & ~FILE_ATTRIBUTE_HIDDEN):FILE_ATTRIBUTE_NORMAL)){Log(L"Restore failed: "+it.path);return false;}
        Journal(it.path,false); it.hid = 0; SHChangeNotify(SHCNE_ATTRIBUTES, SHCNF_PATHW, it.path.c_str(), 0); return true;
    }
    if (In(it.path, Storage())) { std::wstring r = MoveInto(it.path, Dir(CSIDL_DESKTOPDIRECTORY)); if (In(r, Storage())) return false; it.path = r; }
    return true;
}
static std::wstring PutOnDesktop(const std::wstring& target, const std::wstring& title) {
    std::wstring desktop = Dir(CSIDL_DESKTOPDIRECTORY);
    if (In(target, Storage())) {
        std::wstring moved = MoveInto(target, desktop);
        if (In(moved, Storage())) return L"";
        SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, desktop.c_str(), 0);
        return moved;
    }
    std::wstring base = title.empty() ? target.substr(target.find_last_of(L"\\/") + 1) : title;
    size_t dot = base.find_last_of(L'.'); if (dot != std::wstring::npos) base.resize(dot);
    for (auto& ch : base) if (wcschr(L"\\/:*?\"<>|", ch)) ch = L'_';
    if (base.empty()) base = L"Shortcut";
    quietUntil = GetTickCount64() + 4000;
    std::wstring link = desktop + L"\\" + base + L".lnk";
    for (int n = 2; GetFileAttributesW(link.c_str()) != INVALID_FILE_ATTRIBUTES; n++) link = desktop + L"\\" + base + L" (" + std::to_wstring(n) + L").lnk";
    IShellLinkW* shellLink = 0; IPersistFile* persist = 0;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shellLink));
    if (SUCCEEDED(hr)) {
        shellLink->SetPath(target.c_str()); shellLink->SetWorkingDirectory(desktop.c_str());
        HRESULT qhr = shellLink->QueryInterface(IID_PPV_ARGS(&persist));
        if (SUCCEEDED(qhr)) { hr = persist->Save(link.c_str(), TRUE); persist->Release(); } else hr = qhr;
        shellLink->Release();
    }
    if (SUCCEEDED(hr)) SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, desktop.c_str(), 0);
    else { Log(L"Could not create desktop shortcut for: " + target); return L""; }
    return link;
}
static void Round(GraphicsPath& p, RectF r, float d) {
    p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); p.CloseFigure();
}
static void Text(Graphics& g, const std::wstring& s, RectF r, float size, bool px = false, Color ink = Color(255, 245, 245, 255), bool vc = false) {
    static std::map<int, Font*> fonts; static FontFamily* fam[7];
    if (!s.size() && size < 0) { for (auto& f : fonts) delete f.second; fonts.clear(); for (auto& f : fam) { delete f; f = 0; } return; }  // release before GDI+ shuts down
    const wchar_t* faces[]={L"Segoe UI",L"Consolas",L"Segoe UI",L"Consolas",L"Arial",L"Georgia",L"Tahoma"};
    int face=opt[25]?opt[25]+1:int(px);
    FontFamily*& ff=fam[face];if(!ff)ff=new FontFamily(faces[face]);
    const float scales[]={1,.85f,.95f,1.05f,1.15f};size*=scales[opt[26]];
    if((opt[34]&2)&&ink.GetA()==255)ink=Color(ink.GetA(),GetRValue(opt[31]),GetGValue(opt[31]),GetBValue(opt[31]));
    GraphicsState saved=g.Save();Matrix transform;g.GetTransform(&transform);
    REAL matrix[6]{};transform.GetElements(matrix);g.ResetTransform();
    r=RectF(std::round(r.X*matrix[0]+matrix[4]),std::round(r.Y*matrix[3]+matrix[5]),
            std::round(r.Width*matrix[0]),std::round(r.Height*matrix[3]));
    int pixels=max(1,int(std::lround(size*dpi*matrix[3])));
    g.SetPixelOffsetMode(PixelOffsetModeNone);
    g.SetTextRenderingHint(px?TextRenderingHintSingleBitPerPixelGridFit:TextRenderingHintAntiAliasGridFit);
    g.SetTextContrast(3);
    Font*& fp=fonts[(face<<20)|pixels];if(!fp)fp=new Font(ff,float(pixels),FontStyleRegular,UnitPixel);
    Font& font = *fp;
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); if (vc) sf.SetLineAlignment(StringAlignmentCenter); sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsLineLimit);
    if(opt[33]&&ink.GetA()==255){RectF shadow=r;shadow.Offset(dpi,dpi);SolidBrush dark(Color(160,0,0,0));g.DrawString(s.c_str(),-1,&font,shadow,&sf,&dark);}
    SolidBrush white(ink); g.DrawString(s.c_str(), -1, &font, r, &sf, &white);g.Restore(saved);
}
static RECT Work(const RECT& r) { MONITORINFO m{sizeof m}; GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &m); return m.rcWork; }
// One distinct surface per theme. Pure Glass is almost fully transparent: only its rim and glints are drawn.
static void Surface(Graphics& g, int th, GraphicsPath& p, COLORREF tint, bool tinted, bool panel) {
    RectF r; p.GetBounds(&r); const float w = r.Width, h = r.Height; (void)panel;
    if(opt[34]&1){tinted=true;tint=opt[30];}
    auto C = [&](int a, int R, int G, int B, int mul) {
        if (tinted) { R = min(255, GetRValue(tint) * mul / 100); G = min(255, GetGValue(tint) * mul / 100); B = min(255, GetBValue(tint) * mul / 100); }
        return Color((BYTE)a, (BYTE)R, (BYTE)G, (BYTE)B);
    };
    auto fill = [&](Color a, Color b, LinearGradientMode m = LinearGradientModeVertical) { LinearGradientBrush br(r, a, b, m); g.FillPath(&br, &p); };
    auto rim = [&](Color c, float wd) { if(opt[27]==1)return;if(opt[27])wd=(opt[27]-1)*dpi;if(opt[34]&4)c=Color(255,GetRValue(opt[32]),GetGValue(opt[32]),GetBValue(opt[32]));Pen pen(c, wd); g.DrawPath(&pen, &p); };
    auto clipped = [&](auto draw) { g.SetClip(&p); draw(); g.ResetClip(); };
    auto band = [&](float y0, float hh, Color a, Color b) {
        if (panel) { float cap = 30 * dpi; if (hh > cap) { if (y0 > h * .5f) y0 = h - cap; hh = cap; } }
        LinearGradientBrush br(RectF(r.X, r.Y + y0, w, max(1.f, hh)), a, b, LinearGradientModeVertical); clipped([&] { g.FillRectangle(&br, RectF(r.X, r.Y + y0, w, max(1.f, hh))); }); };
    const float d = dpi;
    if(opt[24]){
        int a=opt[24]==3?98:248;
        tinted=true;
        fill(C(a,0,0,0,100),C(a,0,0,0,opt[24]==1?100:52),LinearGradientModeForwardDiagonal);
        if(opt[24]==3)band(0,h*.36f,Color(100,255,255,255),Color(0,255,255,255));
        rim(Color(150,235,240,255),dpi);return;
    }
    switch (th) {
    case 0: fill(C(245, 72, 112, 190, 100), C(245, 34, 62, 130, 55)); band(0, 10 * d, Color(70, 255, 255, 255), Color(0, 255, 255, 255)); rim(Color(150, 205, 222, 255), 1.2f); break;
    case 1: fill(C(150, 96, 80, 215, 100), C(190, 26, 22, 84, 40), LinearGradientModeForwardDiagonal); rim(Color(130, 196, 184, 255), 1.f); break;
    case 2: fill(C(250, 30, 30, 36, 100), C(250, 16, 16, 20, 52)); rim(Color(255, 66, 66, 76), 1.f); break;
    case 3: fill(C(244, 245, 247, 251, 100), C(244, 233, 237, 245, 94)); rim(Color(50, 0, 0, 0), 1.f); break;
    case 4: fill(C(255, 70, 40, 110, 100), C(255, 50, 28, 84, 72)); rim(C(255, 80, 230, 255, 185), 3.f); break;
    case 5:  // liquid glass: bright, rounded, glare and inner glow
        fill(C(100, 205, 228, 255, 100), C(70, 110, 150, 235, 62), LinearGradientModeForwardDiagonal);
        band(0, h * .5f, Color(120, 255, 255, 255), Color(0, 255, 255, 255)); band(h * .72f, h * .28f, Color(0, 255, 255, 255), Color(70, 255, 255, 255));
        rim(Color(210, 255, 255, 255), 1.6f); break;
    case 6: {  // pure glass: clear pane, light-catching edge, thin glint
        fill(C(14, 255, 255, 255, 100), C(5, 255, 255, 255, 100));
        LinearGradientBrush edge(r, C(215, 255, 255, 255, 190), C(35, 255, 255, 255, 190), LinearGradientModeForwardDiagonal); Pen pen(&edge, 1.7f); g.DrawPath(&pen, &p);
        band(2 * d, h * .16f, Color(60, 255, 255, 255), Color(0, 255, 255, 255));
        LinearGradientBrush low(r, Color(0, 255, 255, 255), Color(34, 255, 255, 255), LinearGradientModeVertical); Pen inner(&low, 1.f);
        GraphicsPath q; q.AddPath(&p, FALSE); Matrix m; m.Translate(r.X + w / 2, r.Y + h / 2); m.Scale(1 - 6 * d / w, 1 - 6 * d / h); m.Translate(-(r.X + w / 2), -(r.Y + h / 2)); q.Transform(&m); g.DrawPath(&inner, &q); break; }
    case 7: {  // Windows XP Luna: blue frame, bright title band, green base
        fill(C(255, 36, 106, 230, 100), C(255, 10, 64, 190, 60));
        band(0, min(h * .24f, 28 * d), C(255, 61, 149, 255, 125), C(255, 0, 84, 229, 90)); band(h - min(h * .1f, 14 * d), min(h * .1f, 14 * d), Color(255, 74, 168, 60), Color(255, 38, 112, 32));
        rim(Color(255, 0, 40, 150), 2.4f); break; }
    case 8: {  // Windows 7 Aero: glassy blue-white with diagonal gloss and double edge
        fill(C(120, 170, 208, 244, 100), C(140, 58, 108, 172, 56), LinearGradientModeForwardDiagonal);
        PointF gl[3] = {{r.X, r.Y}, {r.X + w * .62f, r.Y}, {r.X, r.Y + h * .62f}}; SolidBrush sh(Color(62, 255, 255, 255)); clipped([&] { g.FillPolygon(&sh, gl, 3); });
        rim(Color(120, 0, 24, 56), 2.6f); rim(Color(210, 238, 248, 255), 1.f); break; }
    default:  // macOS: dark graphite sheet, hairline border, top highlight
        fill(C(232, 66, 66, 72, 100), C(232, 40, 40, 46, 58)); band(0, 2 * d, Color(60, 255, 255, 255), Color(0, 255, 255, 255)); rim(Color(64, 255, 255, 255), 1.f);
    }
}
// Renders a tile or the panel into a per-pixel-alpha layered window.
static void Paint(HWND w, int idx, bool isPanel, int x, int y, int W, int H) {
    BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
    void* bits; HDC screen = GetDC(0), dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, 0, 0); HGDIOBJ old = SelectObject(dc, bmp);
    float k = isPanel ? 1 : Scale(Sz(folders[idx])) * (idx == pressed ? .96f : 1); int bw = int(W / k + .5f), bh = int(H / k + .5f);
    struct Ic { Icon h; int x, y, s; float a = 1.f; }; std::vector<Ic> draw;
    {
        Group& f = folders[idx]; int th = f.theme < 0 ? opt[0] : f.theme; bool px = th == 4;
        COLORREF tint = f.customColor ? f.color : (COLORREF)opt[12]; bool tinted = (f.customColor || tint != RGB(80, 125, 230));
        Graphics g(dc); g.SetSmoothingMode(px ? SmoothingModeNone : SmoothingModeAntiAlias);
        g.SetTextRenderingHint(px ? TextRenderingHintSingleBitPerPixelGridFit : TextRenderingHintAntiAliasGridFit);
        if (!px) g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.ScaleTransform(k, k);
        static const int diameter[10] = {22, 30, 18, 12, 1, 46, 44, 12, 16, 48};
        const bool compactDock=isPanel&&Dock()&&dockPad==0;
        GraphicsPath p;
        if(compactDock)Round(p,RectF(0,0,float(bw),float(bh)),px?1:S(diameter[th]*3/5));
        else Round(p, RectF(1, 1, bw - 3.f, bh - 3.f), px ? 1 : S(opt[23]?opt[23]*12:diameter[th]));
        if (isPanel && (opt[24]==3 || (!opt[24]&&(th == 1 || th == 5 || th == 8))) && snap) {  // frosted backdrop: blurred snapshot of what lies behind
            Bitmap b(snap, 0); g.SetClip(&p); g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
            g.DrawImage(&b, RectF(0, 0, W, H), (x - snapArea.left) / 16.f, (y - snapArea.top) / 16.f, W / 16.f, H / 16.f, UnitPixel); g.ResetClip();
        }
        bool mini = !isPanel && Sz(f) == 4;
        if (!mini) Surface(g, th, p, tint, tinted, isPanel);
        if (!isPanel && !mini && idx == hov && lvl > 0) { SolidBrush hw(Color(BYTE(38 * lvl), 255, 255, 255)); Pen hp2(Color(BYTE(150 * lvl), 255, 255, 255), 1.6f); g.FillPath(&hw, &p); g.DrawPath(&hp2, &p); }
        auto glyph = [&](int kind, float cx, float cy) {  // 0 plus, 1 back chevron; drawn, so they are exactly centred
            Pen gp(th == 3 ? Color(235, 28, 32, 44) : Color(245, 245, 245, 255), 2.f * dpi); gp.SetStartCap(LineCapRound); gp.SetEndCap(LineCapRound); gp.SetLineJoin(LineJoinRound);
            const float a = 6 * dpi;
            if (kind == 0) { g.DrawLine(&gp, cx - a, cy, cx + a, cy); g.DrawLine(&gp, cx, cy - a, cx, cy + a); }
            else { PointF pts[3] = {{cx + a * .5f, cy - a}, {cx - a * .5f, cy}, {cx + a * .5f, cy + a}}; g.DrawLines(&gp, pts, 3); }
        };
        auto nested = [&](const Group& v, int x, int y, int sz) {
            int th2 = v.theme < 0 ? opt[0] : v.theme; COLORREF vc = FolderPreviewColor(v);
            GraphicsPath fp; Round(fp, RectF((float)x, (float)y, (float)sz, (float)sz), sz * .3f);
            BYTE a = th2 == 6 ? 0x45 : th2 == 3 ? 0xB0 : 0xE8; SolidBrush fl(Color(a, GetRValue(vc), GetGValue(vc), GetBValue(vc))); Pen bd(Color(th2 == 6 ? 0xD0 : 0xB0, 255, 255, 255), 1.2f);
            g.FillPath(&fl, &fp); g.DrawPath(&bd, &fp);
            if (!v.icon.empty()) { draw.push_back({IconFor(v.icon), x + sz * 12 / 100, y + sz * 12 / 100, sz * 76 / 100}); return; }
            int pad = sz * 10 / 100, cs = sz * 36 / 100, gp2 = sz - 2 * pad - 2 * cs;
            for (int z = 0; z < (int)v.items.size() && z < 4; z++) draw.push_back({IconFor(v.items[z].path), x + pad + (z % 2) * (cs + gp2), y + pad + (z / 2) * (cs + gp2), cs});
        };
        auto editField = [&](RectF rc, float sz) {  // inline rename: a field of the surface itself, accent outline, selection and caret
            GraphicsPath hp; Round(hp, rc, (float)S(16)); const bool light = th == 3; SolidBrush fb(light ? Color(46, 0, 0, 0) : Color(74, 255, 255, 255)); Pen ac(Color(235, 96, 205, 255), 1.6f); g.FillPath(&fb, &hp); g.DrawPath(&ac, &hp);
            FontFamily ff(px ? L"Consolas" : L"Segoe UI"); Font ft(&ff, sz * dpi, FontStyleRegular, UnitPixel); StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
            RectF mb; g.MeasureString(editText.empty() ? L" " : editText.c_str(), -1, &ft, rc, &sf, &mb); SolidBrush ink(light ? Color(255, 28, 32, 44) : Color(255, 245, 245, 255));
            if (editAll && !editText.empty()) { SolidBrush sel(Color(130, 96, 205, 255)); g.FillRectangle(&sel, RectF(mb.X, mb.Y + 1, mb.Width, mb.Height - 2)); }
            g.DrawString(editText.c_str(), -1, &ft, rc, &sf, &ink);
            if (!editAll) { float cxp = editText.empty() ? rc.X + rc.Width / 2 : mb.GetRight() - 2 * dpi; Pen cp(Color(255, 96, 205, 255), 1.5f * dpi); g.DrawLine(&cp, cxp, rc.Y + rc.Height * .22f, cxp, rc.Y + rc.Height * .78f); }
        };
        auto hoverBox = [&](RectF rc, float diameter) { GraphicsPath hp; Round(hp, rc, diameter); const bool light = th == 3; SolidBrush hb(light ? Color(26, 0, 0, 0) : Color(36, 255, 255, 255)); Pen hq(light ? Color(70, 0, 0, 0) : Color(100, 255, 255, 255), 1.f); g.FillPath(&hb, &hp); g.DrawPath(&hq, &hp); };
        auto text = [&](const std::wstring& t, RectF r, float sz, bool vc = false) {
            const bool onPlate = !mini; Color ink = th == 3 && onPlate ? Color(255, 28, 32, 44) : Color(255, 245, 245, 255);
            if (!opt[33] && (th == 6 || !onPlate)) { RectF q = r; q.Offset(1, 1); Text(g, t, q, sz, px, Color(th == 6 ? 190 : 150, 0, 0, 0), vc); }
            Text(g, t, r, sz, px, ink, vc);
        };
        std::wstring label = opt[15] && !isPanel ? f.name + L" (" + std::to_wstring(f.items.size()) + L")" : f.name;
        if (mini) {  // looks like an ordinary desktop shortcut
            SolidBrush hit(Color(1, 0, 0, 0)); g.FillRectangle(&hit, 0, 0, W, H);
            if (f.icon.empty()) {
                GraphicsPath q; Round(q, RectF(S(14), S(4), S(48), S(48)), px ? 1 : S(diameter[th] * 3 / 5)); if (f.size == 4) Surface(g, th, q, tint, tinted, false);
                for (int i = 0; i < (int)f.items.size() && i < 4; i++) if (f.size != 4) draw.push_back({IconFor(f.items[i].path), S(8 + (i % 2) * 31), S(2 + (i / 2) * 31), S(28)}); else draw.push_back({IconFor(f.items[i].path), S(18 + (i % 2) * 22), S(8 + (i / 2) * 22), S(18)});
            } else draw.push_back({IconFor(f.icon), S(14), S(4), S(48)});
            text(label, RectF(0, S(56), W, S(34)), 12);
        } else if (!isPanel) {
            if (!f.icon.empty()) draw.push_back({IconFor(f.icon), S(26), S(22), S(64)});
            else for (int i = 0; i < (int)f.items.size() && i < 4; i++)
                draw.push_back({IconFor(f.items[i].path), S(18 + (i % 2) * 44), S(14 + (i / 2) * 42), S(36)});
            text(label, RectF(S(4), S(100), bw - S(8), S(22)), 14);
        } else if (Dock()) { // Compact, scrollable Sliding Dock.
            int end = min((int)view.size(), viewOffset + visibleRows);
            const bool horizontalDock = side >= 2;
            const int iconSize = max(1,(dockCell*2+1)/3);
            const int cell = dockCell;
            auto cellRect = [&](int slot) { return horizontalDock ? RectF((float)(dockPad + slot * cell), 0.f, (float)cell, (float)cell) : RectF(0.f, (float)(dockPad + slot * cell), (float)cell, (float)cell); };
            auto boxFor = [&](int slot) { RectF c = cellRect(slot); c.Inflate(-(float)S(4), -(float)S(4)); return c; };
            if (dockBack) { if (hoverZone == 2) hoverBox(boxFor(0), (float)S(14)); RectF c = cellRect(0); glyph(1, c.X + c.Width / 2, c.Y + c.Height / 2); }
            for (int n = viewOffset; n < end; n++) {
                int slot = n - viewOffset + (dockBack ? 1 : 0); Ref r = view[n]; Group& v = folders[r.g]; RectF c = cellRect(slot);
                int ix = int(c.X + (cell - iconSize) / 2), iy = int(c.Y + (cell - iconSize) / 2);
                if (hoverZone == 10 + n) hoverBox(boxFor(slot), (float)S(14));
                if (r.i < 0) nested(v, ix, iy, iconSize); else { draw.push_back({IconFor(v.items[r.i].path), ix, iy, iconSize}); if (!PathAlive(v.items[r.i].path)) draw.back().a = .4f; }
            }
            if (view.empty() && !dockBack) { if (hoverZone == 1) hoverBox(boxFor(0), (float)S(14)); RectF c = cellRect(0); glyph(0, c.X + c.Width / 2, c.Y + c.Height / 2); }
        } else {
            if (hoverZone == 0) hoverBox(RectF(S(48), S(8), W - S(96), S(38)), S(16));
            if (hoverZone == 1) hoverBox(RectF(W - S(50), S(8), S(40), S(38)), S(16));
            if (hoverZone == 2) hoverBox(RectF(S(8), S(8), S(40), S(38)), S(16));
            if (f.parent <= -3) {  // search field in the style of the surface
                { GraphicsPath sp; Round(sp, RectF((float)S(14), (float)S(8), (float)(W - S(28)), (float)S(38)), (float)S(16)); SolidBrush sfb(th == 3 ? Color(46, 0, 0, 0) : Color(74, 255, 255, 255)); Pen sap(Color(235, 96, 205, 255), 1.6f); g.FillPath(&sfb, &sp); g.DrawPath(&sap, &sp); }
                Pen mag(th == 3 ? Color(200, 40, 44, 60) : Color(230, 255, 255, 255), 1.8f); g.DrawEllipse(&mag, S(27), S(21), S(12), S(12)); g.DrawLine(&mag, S(37.5f), S(31.5f), S(41.5f), S(35.5f));
                if (query.empty()) Text(g, T(L"Начните печатать…", L"Start typing…"), RectF(S(50), S(8), W - S(78), S(38)), 20, px, th == 3 ? Color(150, 60, 64, 80) : Color(150, 245, 245, 255), true);
                else text(query + L"|", RectF(S(50), S(8), W - S(78), S(38)), 20, true);
            } else if (editGroup == idx && editItem == -1) editField(RectF((float)S(48), (float)S(8), (float)(W - S(96)), (float)S(38)), 20);
            else text(query.empty() ? f.name : T(L"Поиск: ", L"Search: ") + query, RectF(S(48), S(8), W - S(96), S(38)), 20, true);
            if (f.parent >= 0) glyph(1, (float)S(28), (float)S(27));
            if (f.parent > -3) glyph(0, (float)(W - S(30)), (float)S(27));
            int end = min((int)view.size(), viewOffset + cols * visibleRows);
            for (int n = viewOffset; n < end; n++) {
                int row = (n - viewOffset) / cols;
                const int sizes[]={48,32,40,52,56};int iconSz=S(int(sizes[opt[28]]*panelScale));
                int cx = S(12 + ((n - viewOffset) % cols) * CW), cy = S(HEAD + row * CH); Ref r = view[n]; Group& v = folders[r.g];
                if (hoverZone == 10 + n) hoverBox(RectF(cx + S(6), cy + S(int(2 * panelScale)), S(CW) - S(12), S(int(90 * panelScale))), S(int(16 * panelScale)));
                if (r.i >= 0) {
                    draw.push_back({IconFor(v.items[r.i].path), cx+(S(CW)-iconSz)/2,cy+S(int(32*panelScale))-iconSz/2,iconSz}); if (!PathAlive(v.items[r.i].path)) draw.back().a = .4f;
                    if (editGroup == r.g && editItem == r.i) editField(RectF((float)(cx + S(6)), (float)(cy + S(int(58 * panelScale))), (float)(S(CW) - S(12)), (float)S(int(26 * panelScale))), 12 * panelScale);
                    else text(v.items[r.i].title, RectF(cx + S(8), cy + S(int(58 * panelScale)), S(CW) - S(16), S(int(32 * panelScale))), 12 * panelScale);
                } else {
                    nested(v, cx+(S(CW)-iconSz)/2,cy+S(int(32*panelScale))-iconSz/2,iconSz);
                    if (editGroup == r.g && editItem == -1) editField(RectF((float)(cx + S(6)), (float)(cy + S(int(58 * panelScale))), (float)(S(CW) - S(12)), (float)S(int(26 * panelScale))), 12 * panelScale);
                    else text(v.name, RectF(cx + S(8), cy + S(int(58 * panelScale)), S(CW) - S(16), S(int(32 * panelScale))), 12 * panelScale);
                }
            }
            if (opt[18] && cols * visibleRows > 0 && (int)view.size() > cols * visibleRows) {
                std::wstring dots; int per = cols * visibleRows; for (int q = 0; q * per < (int)view.size(); q++) dots += q == viewOffset / per ? L"● " : L"○ ";
                text(dots, RectF(0, H - S(18), W, S(16)), 10);
            }
            if (view.empty()) text(query.empty() && f.parent > -3 ? T(L"Перетащите файлы или нажмите +", L"Drop files or click +") : T(L"Ничего не найдено", L"Nothing found"), RectF(0, S(HEAD + 34), W, S(24)), 13);
        }
    }
    if (!isPanel && selectedFolders.size() > 1 && IsFolderSelected(idx)) {  // group selection: soft rounded ring, no hard frame
        GraphicsPath ring; Round(ring, RectF(2, 2, bw - 5.f, bh - 5.f), S(22)); SolidBrush wash(Color(34, 105, 175, 255)); Pen pen(Color(170, 120, 190, 255), 1.5f);
        Graphics sg(dc); sg.SetSmoothingMode(SmoothingModeAntiAlias); sg.ScaleTransform(k, k); sg.FillPath(&wash, &ring); sg.DrawPath(&pen, &ring);
    }
    GdiFlush();
    { Graphics ig(dc); ig.SetInterpolationMode(InterpolationModeHighQualityBicubic); ig.SetPixelOffsetMode(PixelOffsetModeHighQuality);
      for (auto& i : draw) {
          if (i.h.b && i.a < 1.f) { ImageAttributes ia; ColorMatrix cm = {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, i.a, 0, 0, 0, 0, 0, 1}; ia.SetColorMatrix(&cm);
              ig.DrawImage(i.h.b, Rect(int(i.x * k), int(i.y * k), int(i.s * k), int(i.s * k)), 0, 0, (int)i.h.b->GetWidth(), (int)i.h.b->GetHeight(), UnitPixel, &ia); }
          else if (i.h.b) ig.DrawImage(i.h.b, Rect(int(i.x * k), int(i.y * k), int(i.s * k), int(i.s * k)));
          else if (i.h.h) DrawIconEx(dc, int(i.x * k), int(i.y * k), i.h.h, int(i.s * k), int(i.s * k), 0, 0, DI_NORMAL);
      } }
    if (isPanel) {
        if (pdc) { DeleteDC(pdc); DeleteObject(pbmp); }
        pdc = dc; pbmp = bmp; pbits = bits; full = {W, H}; ReleaseDC(0, screen); return;
    }
    POINT pos{x, y}, zero{}; SIZE size{W, H}; BLENDFUNCTION bf{AC_SRC_OVER, 0, BYTE(opt[2] * 255 / 100 * (Rev(folders[idx]) ? .25f + .75f * (idx == hov ? lvl : 0) : 1)), AC_SRC_ALPHA};
    UpdateLayeredWindow(w, screen, &pos, &size, dc, &zero, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc); ReleaseDC(0, screen);
}
static void TilePaint(int i) { Group& f = folders[i]; SIZE z = TileSize(Sz(f)); Paint(tiles[i], i, false, f.x, f.y, z.cx, z.cy); }
static void RefreshSelection() { for (int k = 0; k < (int)tiles.size()&&k<(int)folders.size(); ++k) if (tiles[k]) TilePaint(k); }
static std::vector<RECT> DesktopIconRects();
static LRESULT CALLBACK MarqueeWndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{}; HDC dc = BeginPaint(w, &ps);
        RECT r{}; GetClientRect(w, &r);
        HBRUSH fill = CreateSolidBrush(RGB(70, 145, 245));
        FillRect(dc, &r, fill); DeleteObject(fill);
        HPEN pen = CreatePen(PS_DOT, 1, RGB(205, 230, 255));
        HGDIOBJ oldPen = SelectObject(dc, pen); HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
        Rectangle(dc, 0, 0, r.right, r.bottom);
        SelectObject(dc, oldBrush); SelectObject(dc, oldPen); DeleteObject(pen);
        EndPaint(w, &ps); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static void DrawMarquee(POINT a, POINT b) {
    RECT r{min(a.x, b.x), min(a.y, b.y), max(a.x, b.x), max(a.y, b.y)};
    if (r.right <= r.left) ++r.right;
    if (r.bottom <= r.top) ++r.bottom;
    if (!marqueeWnd) {
        marqueeWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
            L"DFMarquee", L"", WS_POPUP, r.left, r.top, r.right-r.left, r.bottom-r.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (marqueeWnd) SetLayeredWindowAttributes(marqueeWnd, 0, 72, LWA_ALPHA);
    }
    if (marqueeWnd) {
        SetWindowPos(marqueeWnd, HWND_TOPMOST, r.left, r.top, max<LONG>(1L, r.right-r.left), max<LONG>(1L, r.bottom-r.top), SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(marqueeWnd, nullptr, FALSE);
        UpdateWindow(marqueeWnd);
    }
}
static void HideMarquee() { if (marqueeWnd) ShowWindow(marqueeWnd, SW_HIDE); }
static HWND DesktopListView();
static bool IsDesktopBackgroundPoint(POINT p) {
    HWND hit = WindowFromPoint(p);
    for (HWND w = hit; w; w = GetParent(w)) {
        wchar_t name[64]{}; GetClassNameW(w, name, 64);
        if (!wcscmp(name, L"DFTile") || !wcscmp(name, L"DFPanel")) return false;
        if (!wcscmp(name,L"SysListView32")) return w==DesktopListView();
        if (!wcscmp(name, L"SHELLDLL_DefView") ||
            !wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW")) return true;
    }
    return false;
}
static LRESULT CALLBACK DesktopMouseProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp == WM_LBUTTONDOWN && lp && mainWnd) { DWORD pid = 0; GetWindowThreadProcessId(WindowFromPoint(((MSLLHOOKSTRUCT*)lp)->pt), &pid); if (pid != GetCurrentProcessId()) PostMessageW(mainWnd, WM_APP + 6, 0, 0); }
    if (code == HC_ACTION) {
        const MSLLHOOKSTRUCT* m = (const MSLLHOOKSTRUCT*)lp;
        POINT p = m->pt;
        if (wp == WM_LBUTTONDOWN) {
            marqueeActive = marqueeMoved = marqueeDrawn = false;
            if (open_ < 0 && IsDesktopBackgroundPoint(p)) {
                static DWORD last=0;static POINT pos{};
                if(opt[21]&&last&&m->time-last<=GetDoubleClickTime()&&abs(pos.x-p.x)<GetSystemMetrics(SM_CXDOUBLECLK)&&abs(pos.y-p.y)<GetSystemMetrics(SM_CYDOUBLECLK)){
                    PostMessageW(mainWnd,WM_APP+10,0,MAKELPARAM(p.x,p.y));last=0;
                }else{last=m->time;pos=p;}
                {
                    marqueeActive = true; marqueeStart = marqueeCurrent = p;
                    marqueeCtrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                }
            }
        } else if (wp == WM_MOUSEMOVE && marqueeActive) {
            if (!marqueeMoved && abs(p.x - marqueeStart.x) + abs(p.y - marqueeStart.y) >= S(5)) marqueeMoved = true;
            if (marqueeMoved && marqueeCtrl && !marqueeDrawn) { for (const RECT& r : DesktopIconRects()) if (PtInRect(&r, marqueeStart)) { marqueeActive = marqueeMoved = false; break; } }
            if (marqueeMoved && marqueeCtrl) {
                marqueeCurrent = p; DrawMarquee(marqueeStart, marqueeCurrent); marqueeDrawn = true;
            }
        } else if (wp == WM_LBUTTONUP && marqueeActive) {
            HideMarquee();
            if (marqueeMoved) {
                RECT box{min(marqueeStart.x, p.x), min(marqueeStart.y, p.y), max(marqueeStart.x, p.x), max(marqueeStart.y, p.y)};
                if (marqueeCtrl) {
                    for (int k = 0; k < (int)tiles.size(); ++k) if (tiles[k]) {
                        RECT r{}, overlap{}; GetWindowRect(tiles[k], &r);
                        if (IntersectRect(&overlap, &box, &r) && !IsFolderSelected(k)) selectedFolders.push_back(k);
                    }
                } else selectedFolders.clear();  // plain drags belong to Explorer's own selection
                selectionAnchor = selectedFolders.empty() ? -1 : selectedFolders.back();
                RefreshSelection();
            } else if (!marqueeCtrl) {
                selectedFolders.clear(); selectionAnchor = -1; RefreshSelection();
            }
            marqueeActive = marqueeMoved = marqueeDrawn = false;
        }
    }
    return CallNextHookEx(desktopMouseHook, code, wp, lp);
}
// Renders the complete panel surface at the current animation step; animation never crops the content.
static void Present() {
    // Animate the already-rendered panel surface. Keeping the original 32-bit
    // premultiplied-alpha pixels avoids theme corruption during zoom animations.
    float t = max(0.f, min(1.f, step / 100.f));
    float e = 1.f - powf(1.f - t, 3.f);
    POINT p = at; SIZE z = full;
    HDC source = pdc, temp = 0; HBITMAP scaled = 0; HGDIOBJ old = 0;
    int alpha = int(opt[2] * 255 / 100.f * e);
    int style = max(0, min(4, opt[9]));
    if (style == 4) { float u = t - 1; e = 1 + 2.7f * u * u * u + 1.7f * u * u; }
    if (Dock() && side >= 0) {  // the dock grows out of the folder edge, content stays put
        SIZE zz = full; POINT pp = at, src{0, 0}; float ee = max(0.f, min(1.f, e));
        if (side < 2) { zz.cy = max(1, int(full.cy * ee)); if (side == 1) { src.y = full.cy - zz.cy; pp.y = at.y + full.cy - zz.cy; } }
        else { zz.cx = max(1, int(full.cx * ee)); if (side == 3) { src.x = full.cx - zz.cx; pp.x = at.x + full.cx - zz.cx; } }
        BLENDFUNCTION b2{AC_SRC_OVER, 0, BYTE(opt[2] * 255 / 100), AC_SRC_ALPHA}; UpdateLayeredWindow(panel, 0, &pp, &zz, pdc, &src, 0, &b2, ULW_ALPHA); return;
    }
    int travel = S(6 + max(0, min(4, opt[11])) * 5);

    // Every motion style follows the actual opening edge.
    if (style == 0) { // Fade + subtle movement from the folder edge
        int nudge = int(travel * 1.4f * (1.f - e));
        if (side == 0) p.y -= nudge;
        else if (side == 1) p.y += nudge;
        else if (side == 2) p.x -= nudge;
        else if (side == 3) p.x += nudge;
        else p.y += nudge;
    } else if (style == 1) { // Full directional slide
        if (side == 0) p.y -= int(travel * 3.2f * (1.f - e));
        else if (side == 1) p.y += int(travel * 3.2f * (1.f - e));
        else if (side == 2) p.x -= int(travel * 3.2f * (1.f - e));
        else if (side == 3) p.x += int(travel * 3.2f * (1.f - e));
        else p.y += int(travel * (1.f - e));
    } else if ((style == 2 || style == 4) && pbits && full.cx > 0 && full.cy > 0) {
        float k = style == 2 ? .5f + .5f * e : .7f + .3f * e;
        z.cx = max(1, int(full.cx * k)); z.cy = max(1, int(full.cy * k));
        { int axc = int(anchor.left + anchor.right) / 2, ayc = int(anchor.top + anchor.bottom) / 2, ax = (int)at.x, ay = (int)at.y; int pvx = max(ax, min(axc, ax + (int)full.cx)), pvy = max(ay, min(ayc, ay + (int)full.cy)); p.x = pvx + int((ax - pvx) * k); p.y = pvy + int((ay - pvy) * k); }

        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = z.cx;
        bi.bmiHeader.biHeight = -z.cy;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* outBits = nullptr;
        HDC screen = GetDC(0);
        temp = CreateCompatibleDC(screen);
        scaled = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &outBits, nullptr, 0);
        ReleaseDC(0, screen);
        if (temp && scaled && outBits) {
            old = SelectObject(temp, scaled);
            Bitmap from(full.cx, full.cy, full.cx * 4, PixelFormat32bppPARGB, (BYTE*)pbits), to(z.cx, z.cy, z.cx * 4, PixelFormat32bppPARGB, (BYTE*)outBits);
            { Graphics gg(&to); gg.SetCompositingMode(CompositingModeSourceCopy); gg.SetInterpolationMode(InterpolationModeHighQualityBilinear);
              gg.DrawImage(&from, Rect(0, 0, z.cx, z.cy), 0, 0, full.cx, full.cy, UnitPixel); }
            GdiFlush();
            source = temp;
        } else {
            if (scaled) DeleteObject(scaled);
            if (temp) DeleteDC(temp);
            temp = 0; scaled = 0; source = pdc; z = full; p = at;
        }
    }

    POINT zero{};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, BYTE(max(0, min(255, alpha))), AC_SRC_ALPHA};
    UpdateLayeredWindow(panel, 0, &p, &z, source, &zero, 0, &bf, ULW_ALPHA);
    if (temp) { SelectObject(temp, old); DeleteObject(scaled); DeleteDC(temp); }
}
static HWND DesktopListView() {
    HWND prog = FindWindowW(L"Progman", 0);
    HWND view = prog ? FindWindowExW(prog, 0, L"SHELLDLL_DefView", 0) : 0;
    for (HWND ww = 0; !view && (ww = FindWindowExW(0, ww, L"WorkerW", 0));)
        view = FindWindowExW(ww, 0, L"SHELLDLL_DefView", 0);
    return view ? FindWindowExW(view, 0, L"SysListView32", 0) : 0;
}
static POINT gridBase{}; static std::vector<RECT> deskAreas;  // screen position of a real desktop icon cell
static DWORD_PTR ListMsg(HWND list, UINT msg, WPARAM wp, LPARAM lp) {  // never block on a busy Explorer
    DWORD_PTR r = 0; if (!SendMessageTimeoutW(list, msg, wp, lp, SMTO_ABORTIFHUNG | SMTO_BLOCK, 150, &r)) return 0; return r;
}
static std::vector<RECT> DesktopIconRects() {
    std::vector<RECT> out; { POINT o{}; HWND l0 = DesktopListView(); if (l0) ClientToScreen(l0, &o); gridBase = o; } HWND list = DesktopListView(); if (!list) return out;
    int count = min(600, (int)ListMsg(list, LVM_GETITEMCOUNT, 0, 0)); const ULONGLONG started = GetTickCount64();
    DWORD spacing = (DWORD)ListMsg(list, LVM_GETITEMSPACING, FALSE, 0);
    int cx = max(S(64), (int)LOWORD(spacing)), cy = max(S(72), (int)HIWORD(spacing));
    // Open the Explorer process and allocate the cross-process POINT only once.
    // The old per-icon allocation was slow and could intermittently omit occupied cells.
    DWORD pid = 0; GetWindowThreadProcessId(list, &pid);
    HANDLE process = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, pid);
    LPVOID remote = process ? VirtualAllocEx(process, nullptr, 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : nullptr;
    if (!remote) {
        if (process) CloseHandle(process);
        static bool logged = false; if (!logged) { logged = true; Log(L"Could not inspect Explorer desktop icon positions; icon collision check is off"); }
        return out;
    }
    deskAreas.clear();
    { UINT na = 0; DWORD_PTR rr = 0;
      if (SendMessageTimeoutW(list, LVM_GETNUMBEROFWORKAREAS, 0, (LPARAM)remote, SMTO_ABORTIFHUNG, 100, &rr) && ReadProcessMemory(process, remote, &na, sizeof na, nullptr) && na > 0 && na <= 8 &&
          SendMessageTimeoutW(list, LVM_GETWORKAREAS, na, (LPARAM)remote, SMTO_ABORTIFHUNG, 100, &rr)) {
          RECT wr[8]{}; if (ReadProcessMemory(process, remote, wr, sizeof(RECT) * na, nullptr))
              for (UINT k = 0; k < na; k++) { POINT a{wr[k].left, wr[k].top}, b{wr[k].right, wr[k].bottom}; ClientToScreen(list, &a); ClientToScreen(list, &b); deskAreas.push_back({a.x, a.y, b.x, b.y}); }
      } }
    for (int i = 0; i < count; ++i) {
        DWORD_PTR result = 0; POINT pt{};
        BOOL sent = (BOOL)SendMessageTimeoutW(list, LVM_GETITEMPOSITION, i, (LPARAM)remote, SMTO_ABORTIFHUNG, 100, &result);
        if (GetTickCount64() - started > 400) break;  // a slow Explorer must not freeze us
        if (!sent || !result || !ReadProcessMemory(process, remote, &pt, sizeof(pt), nullptr)) continue;
        ClientToScreen(list, &pt); if (out.empty()) gridBase = pt;
        out.push_back({pt.x - S(4), pt.y - S(4), pt.x + cx, pt.y + cy});
    }
    VirtualFreeEx(process, remote, 0, MEM_RELEASE); CloseHandle(process);
    return out;
}
static SIZE Grid(int& x, int& y) {
    HWND list = DesktopListView(); DWORD spacing = list ? (DWORD)ListMsg(list, LVM_GETITEMSPACING, FALSE, 0) : 0;
    int cx = LOWORD(spacing) ? (int)LOWORD(spacing) : S(76);
    int cy = HIWORD(spacing) ? (int)HIWORD(spacing) : S(100);
    // Explorer's desktop icon grid is anchored to the desktop ListView's client origin,
    // not to each monitor's work-area origin. The latter breaks on left/upper monitors.
    POINT origin = gridBase;
    auto snap = [](int value, int base, int step) {
        if (step <= 0) return value;
        double cell = double(value - base) / double(step);
        return base + (int)std::lround(cell) * step;
    };
    x = snap(x, origin.x, cx); y = snap(y, origin.y, cy);
    return {cx, cy};
}
static bool PositionFreeWithIcons(int i, int x, int y, int upto, const std::vector<RECT>& iconsOnDesktop) {
    SIZE z = TileSize(Sz(folders[i])); RECT a{x, y, x + z.cx, y + z.cy}, b{}; RECT wa = Work(a);
    if (a.left < wa.left || a.top < wa.top || a.right > wa.right || a.bottom > wa.bottom) return false;
    RECT inner{a.left + S(8), a.top + S(8), a.right - S(8), a.bottom - S(8)};
    for (const RECT& icon : iconsOnDesktop) { RECT ic = icon; InflateRect(&ic, -S(8), -S(6)); if (IntersectRect(&b, &inner, &ic)) return false; }
    for (int j = 0; j < upto && j < (int)folders.size(); j++) {
        if (j == i || folders[j].parent >= 0) continue;
        SIZE q = TileSize(Sz(folders[j])); RECT other{folders[j].x, folders[j].y, folders[j].x + q.cx, folders[j].y + q.cy};
        if (IntersectRect(&b, &a, &other)) return false;
    }
    return true;
}
static bool PositionFree(int i, int x, int y, int upto) { return PositionFreeWithIcons(i, x, y, upto, DesktopIconRects()); }
static bool PlaceWithIcons(int i, int& x, int& y, int upto, const std::vector<RECT>& iconsOnDesktop) {
    int bx = x, by = y; SIZE c = Grid(x, y), z = TileSize(Sz(folders[i]));
    if (opt[8]) {  // nearest free grid cell on this monitor
        RECT a{bx, by, bx + z.cx, by + z.cy}, wa = Work(a); long long best = -1; int rx = 0, ry = 0;
        POINT base = gridBase; { POINT mid{bx + z.cx / 2, by + z.cy / 2}; for (auto& ar : deskAreas) if (PtInRect(&ar, mid)) { base = {ar.left, ar.top}; RECT cut; if (IntersectRect(&cut, &wa, &ar)) wa = cut; } }
        int x0 = base.x + (int)floor(double(wa.left - base.x) / c.cx) * c.cx, y0 = base.y + (int)floor(double(wa.top - base.y) / c.cy) * c.cy;
        for (int py = y0; py + z.cy <= wa.bottom; py += c.cy) for (int px = x0; px + z.cx <= wa.right; px += c.cx) {
            if (px < wa.left || py < wa.top) continue;
            long long dx = px - bx, dy = py - by, d = dx * dx + dy * dy;
            if ((best < 0 || d < best) && PositionFreeWithIcons(i, px, py, upto, iconsOnDesktop)) { best = d; rx = px; ry = py; }
        }
        if (best >= 0) { x = rx; y = ry; return true; }
        return false;
    }
    x = bx; y = by; c = {S(12), S(12)};
    for (int r = 0; r < 100; r++) for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
        if (max(abs(dx), abs(dy)) != r) continue;
        int px = bx + dx * c.cx, py = by + dy * c.cy;
        if (PositionFreeWithIcons(i, px, py, upto, iconsOnDesktop)) { x = px; y = py; return true; }
    }
    return false;
}
static bool Place(int i, int& x, int& y, int upto) {
    return PlaceWithIcons(i, x, y, upto, DesktopIconRects());
}
static void Animate() {
    static const int durations[] = {120, 180, 240, 320, 450};
    int preset = max(0, min(4, opt[10])); int delta = max(1, (1500 + durations[preset] / 2) / durations[preset]);
    step = max(0, min(100, step + dir * delta)); Present();
    if (step >= 100 || step <= 0) { KillTimer(panel, 1); if (step <= 0) ShowWindow(panel, SW_HIDE); }
}
static void EndRename(bool keep); static void HideTip();
static void ClosePanel() {
    HideTip(); if (editGroup >= 0) EndRename(true);
    if (open_ >= 0 && open_ < (int)folders.size() && folders[open_].parent == -3) folders[open_].parent = -4;  // finished search group, dropped on the next rebuild
    if (open_ < 0) return; open_ = -1;
    if (opt[3]) { dir = -1; if (step <= 0) step = 100; SetTimer(panel, 1, 15, 0); }
    else ShowWindow(panel, SW_HIDE);
}
static void AutoCollapse() {  // panels of unpinned folders fold when the user works elsewhere
    if (!opt[4]) return; int keep = curSlot;
    for (int k = 0; k < (int)slots.size(); k++) { Select(k); if (open_ >= 0 && open_ < (int)folders.size() && !folders[open_].pinned) ClosePanel(); }
    Select(keep);
}
static void CloseAllPanels() { int keep = curSlot; for (int k = 0; k < (int)slots.size(); k++) { Select(k); ClosePanel(); } Select(keep); }
static void Show() {
    view.clear(); std::wstring q = query; if (!q.empty()) CharLowerW(&q[0]);
    const bool searching = folders[open_].parent == -3;
    for (int g = 0; g < (int)folders.size(); g++) {
        if (q.empty() && folders[g].parent == open_) view.push_back({g, -1});
        if (searching ? folders[g].parent > -3 : (!q.empty() || g == open_)) for (int i = 0; i < (int)folders[g].items.size(); i++) {
            std::wstring t = folders[g].items[i].title; if (!t.empty()) CharLowerW(&t[0]);
            if (t.find(q) != t.npos) view.push_back({g, i});
        }
    }
    if (searching) std::sort(view.begin(), view.end(), [](const Ref& a, const Ref& b) { return lstrcmpiW(folders[a.g].items[a.i].title.c_str(), folders[b.g].items[b.i].title.c_str()) < 0; });
    RECT wa = Work(anchor), t = anchor; int n = (int)view.size(), gap = S(8);
    int waW = max(1, (int)(wa.right - wa.left)), waH = max(1, (int)(wa.bottom - wa.top));
    side = -1;
    if (opt[7] && t.right > t.left) {
        int d[] = {int(t.top - wa.top), int(wa.bottom - t.bottom), int(t.left - wa.left), int(wa.right - t.right)};
        side = (int)(std::min_element(d, d + 4) - d);
    } else side = (wa.bottom - t.bottom >= t.top - wa.top) ? 0 : 1;
    // Scale the opened surface from the actual desktop tile dimensions.
    // Small/large desktop folders therefore produce proportionally smaller/larger panels.
    SIZE sourceTile = TileSize(Sz(folders[open_]));
    float sx = sourceTile.cx / float(S(116)), sy = sourceTile.cy / float(S(128));
    panelScale = max(0.78f, min(1.45f, (sx + sy) * 0.5f));
    CW = max(76, int((96+4*opt[29]) * panelScale + 0.5f));
    CH = max(76, int((96+4*opt[29]) * panelScale + 0.5f));
    HEAD = max(42, int(52 * panelScale + 0.5f));

    if (Dock()) {
        // Dock orientation follows the nearest desktop edge:
        // top/bottom folders -> vertical dock; left/right folders -> horizontal dock.
        const bool horizontalDock = side >= 2;
        dockBack = folders[open_].parent >= 0;
        auto root=VisibleDockAnchor(t.right-t.left,t.bottom-t.top,dpi);
        const int cross=horizontalDock?root.h:root.w;
        dockPad=root.pad;
        const int span=side==0?wa.bottom-t.bottom:side==1?t.top-wa.top:side==2?wa.right-t.right:t.left-wa.left;
        const auto layout=DockMetrics(cross,span-gap,dockPad,dockBack,!view.empty());
        dockCell=layout.cell;
        const int maxSlots=layout.capacity;
        const int contentSlots = max(0, maxSlots - (dockBack ? 1 : 0));
        cols = 1;
        visibleRows = min(contentSlots, (int)view.size());
        viewOffset = min(viewOffset, max(0, (int)view.size() - visibleRows));
        const int slots = max(1, visibleRows + (dockBack ? 1 : 0));
        const int W = horizontalDock ? (2*dockPad+slots*dockCell) : dockCell;
        const int H = horizontalDock ? dockCell : (2*dockPad+slots*dockCell);
        const int gapDock = S(8);
        int x = t.left + root.x + (root.w-W)/2;
        int y = t.top + ((t.bottom - t.top) - H) / 2;
        const int line=t.top+root.y+root.h/2;
        if (side == 0) y = t.bottom + gapDock;          // top -> down
        else if (side == 1) y = t.top + root.y - gapDock - H;   // bottom -> up
        else if (side == 2) {
            x = t.left + root.x + root.w + gapDock;                     // left -> right
            y = line - H / 2;
        } else if (side == 3) {
            x = t.left + root.x - gapDock - W;                  // right -> left
            y = line - H / 2;
        }
        // Clamp only when the dock would cross the monitor work-area boundary.
        // On normal placements this preserves exact alignment with the folder center.
        at.x = max((int)wa.left, min(x, (int)wa.right - W));
        at.y = max((int)wa.top, min(y, (int)wa.bottom - H));
        Paint(panel, open_, true, at.x, at.y, W, H); Present();
        return;
    }
    int availW = waW - S(24), availH = waH - S(HEAD + 12);
    if (side >= 2) {
        availW = (side == 2 ? wa.right - t.right : t.left - wa.left) - gap - S(24);
        if (availW < S(CW)) { side = (wa.bottom - t.bottom >= t.top - wa.top) ? 0 : 1; availW = waW - S(24); }
    }
    if (side == 0) availH = wa.bottom - t.bottom - gap - S(HEAD + 12);
    else if (side == 1) availH = t.top - wa.top - gap - S(HEAD + 12);
    if (availH < S(CH)) { side = -1; availH = waH - S(HEAD + 12); }
    if (side < 0) { side = (wa.bottom - t.bottom >= t.top - wa.top) ? 0 : 1; int freeH = (int)max(wa.bottom - t.bottom, t.top - wa.top) - gap - S(HEAD + 12); availH = max(S(CH), freeH); }
    int maxCols = max(1, availW / S(CW)), maxRows = max(1, availH / S(CH));
    int c = max(1, min(opt[1], maxCols)); if (n > c * maxRows) c = min(maxCols, (n + maxRows - 1) / maxRows);
    cols = max(1, c); int rows = max(1, min(maxRows, (n + cols - 1) / cols)); if (opt[18]) rows = min(rows, 3); visibleRows = rows;
    if (opt[18]) viewOffset -= viewOffset % (cols * rows);
    if (!opt[18]) viewOffset = min(viewOffset, max(0, n - cols * visibleRows));
    else viewOffset = max(0, min(viewOffset, (n - 1) / (cols * rows) * cols * rows));
    int W = min(waW, S(24 + cols * CW)), H = min(waH, S(HEAD + 12 + CH * rows + (opt[18] ? 14 : 0)));
    int x = t.left, y = t.bottom + gap;
    if (side == 1) y = t.top - gap - H;
    if (side == 2) { x = t.right + gap; y = t.top; }
    if (side == 3) { x = t.left - gap - W; y = t.top; }
    at.x = max((int)wa.left, min(x, (int)wa.right - W)); at.y = max((int)wa.top, min(y, (int)wa.bottom - H));
    Paint(panel, open_, true, at.x, at.y, W, H); Present();
}
static HWND NewPanelWindow() { return CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_ACCEPTFILES, L"DFPanel", L"", WS_POPUP, 0, 0, 0, 0, 0, 0, GetModuleHandleW(0), 0); }
static void OpenPanel(int i, RECT from, bool extra = false) {
    for (int k = 0; k < (int)slots.size(); k++) if ((k == curSlot ? open_ : slots[k].open_) == i) { Select(k); ClosePanel(); return; }
    if (!extra) { int keep = curSlot; for (int k = 0; k < (int)slots.size(); k++) { Select(k); if (open_ >= 0 && !folders[open_].pinned) ClosePanel(); } Select(keep); }
    int freeSlot = -1; for (int k = 0; k < (int)slots.size(); k++) if ((k == curSlot ? open_ : slots[k].open_) < 0) { freeSlot = k; break; }
    if (freeSlot < 0) { slots.push_back(PanelState{}); slots.back().panel = NewPanelWindow(); freeSlot = (int)slots.size() - 1; }
    Select(freeSlot);
    KillTimer(panel, 1); ShowWindow(panel, SW_HIDE); hoverZone = -1;
    anchor = from; open_ = i; query.clear(); viewOffset = 0; step = opt[3] ? 0 : 100; dir = 1;
    const Group& og = folders[i]; const int th0 = og.theme < 0 ? opt[0] : og.theme; const bool glass = th0 == 1 || th0 == 5 || th0 == 8;
    if (!glass && snap) { DeleteObject(snap); snap = 0; }
    snapArea = Work(anchor); int W = snapArea.right - snapArea.left, H = snapArea.bottom - snapArea.top;
    if (glass) {
    HDC sc = GetDC(0), dc = CreateCompatibleDC(sc); if (snap) DeleteObject(snap);
    snap = CreateCompatibleBitmap(sc, W / 16, H / 16); HGDIOBJ o = SelectObject(dc, snap);
    SetStretchBltMode(dc, HALFTONE); StretchBlt(dc, 0, 0, W / 16, H / 16, sc, snapArea.left, snapArea.top, W, H, SRCCOPY);
    SelectObject(dc, o); DeleteDC(dc); ReleaseDC(0, sc);
    }
    iconDeadline = GetTickCount64() + 80; iconsPending = false; Show(); iconDeadline = 0; if (iconsPending) SetTimer(panel, 41, 15, 0);
    ShowWindow(panel, SW_SHOW); SetWindowPos(panel, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); SetForegroundWindow(panel); if (opt[3]) SetTimer(panel, 1, 15, 0);
}
static void RebuildImpl() {
    CloseAllPanels(); hov = -1;
    for (int k = (int)folders.size() - 1; k >= 0; k--) if (folders[k].parent <= -3) { folders.erase(folders.begin() + k); for (auto& g : folders) if (g.parent > k) g.parent--; } for (HWND w : tiles) DestroyWindow(w); tiles.assign(folders.size(), 0);
    selectedFolders.erase(std::remove_if(selectedFolders.begin(), selectedFolders.end(), [](int k) { return k < 0 || k >= (int)folders.size() || folders[k].parent != -1; }), selectedFolders.end());
    const std::vector<RECT> deskIcons = DesktopIconRects();
    for (int i = 0; i < (int)folders.size(); i++) {
        if (folders[i].parent != -1) continue;
        // Owned by Progman so that Win+D does not hide the tiles.
        HWND w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_ACCEPTFILES,
            L"DFTile", L"", WS_POPUP, 0, 0, 0, 0, FindWindowW(L"Progman", 0), 0, 0, 0);
        SetWindowLongPtrW(w, GWLP_USERDATA, i); tiles[i] = w;
        Group& f = folders[i];
        POINT c{f.x + S(50), f.y + S(50)};
        if (!MonitorFromPoint(c, MONITOR_DEFAULTTONULL)) {
            MONITORINFO primary{sizeof primary};
            HMONITOR pm = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
            if (pm && GetMonitorInfoW(pm, &primary)) {
                f.x = primary.rcWork.left + S(60 + (i % 8) * 24);
                f.y = primary.rcWork.top + S(60 + (i % 8) * 24);
            } else f.x = f.y = S(60 + i * 30);
        }
        if (opt[8] || !PositionFreeWithIcons(i, f.x, f.y, i, deskIcons)) {
            int x = f.x, y = f.y;
            if (PlaceWithIcons(i, x, y, i, deskIcons)) { f.x = x; f.y = y; }
            else { Log(L"No free desktop cell for folder: " + f.name); ShowWindow(w, SW_HIDE); continue; }
        }
        TilePaint(i);
        SetWindowPos(w, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (hidden || fullscr ? 0 : SWP_SHOWWINDOW));
    }
}
static void Rebuild() {
    iconDeadline = GetTickCount64() + 60; iconsPending = false; RebuildImpl(); iconDeadline = 0;
    if (iconsPending && mainWnd) SetTimer(mainWnd, 40, 15, 0);
}
static void Changed() { Save(); Rebuild(); }
static void Refresh() { Save(); for (int k = 0; k < (int)tiles.size(); ++k) if (tiles[k]) TilePaint(k); if (open_ >= 0) Show(); }
static bool DesktopOrigin(const std::wstring& p){
    return In(p,Dir(CSIDL_DESKTOPDIRECTORY))||In(p,Dir(CSIDL_COMMON_DESKTOPDIRECTORY));
}
static bool ShortcutFile(const std::wstring& path){
    auto dot=path.find_last_of(L'.');if(dot==path.npos)return false;
    auto ext=path.c_str()+dot;
    return !_wcsicmp(ext,L".lnk")||!_wcsicmp(ext,L".url")||!_wcsicmp(ext,L".appref-ms");
}
static void AddPath(int i, const std::wstring& p,bool dropped=false) {
    std::wstring n = p.substr(p.find_last_of(L'\\') + 1); size_t d = n.rfind(L'.');
    if (d != n.npos && d > 0) n.resize(d);
    auto& list=folders[i].items;
    auto existing=std::find_if(list.begin(),list.end(),[&](const Item& it){return !_wcsicmp(it.path.c_str(),p.c_str());});
    const bool duplicate=existing!=list.end();
    bool hide=DesktopOrigin(p)&&(!portable||(dropped&&ShortcutFile(p)));
    if(duplicate&&!hide)return;
    Item item{p,n.empty()?p:n};
    if(hide){
        DWORD attr=GetFileAttributesW(p.c_str());
        if(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_HIDDEN)&&
           !(portable&&(attr&FILE_ATTRIBUTE_DIRECTORY))){
            const bool recorded=Journal(p,true);
            if(!recorded||!SetFileAttributesW(p.c_str(),(attr&~FILE_ATTRIBUTE_NORMAL)|FILE_ATTRIBUTE_HIDDEN)){
                if(recorded)Journal(p,false);
                Log(L"Cannot hide original: "+p);
                UiBox(mainWnd,T(L"Оригинал остался видимым. Проверьте права на ярлык и доступ к папке данных.",L"Original remains visible. Check shortcut permissions and the data folder.").c_str(),L"Desktop Folders",MB_ICONWARNING);
                if(dropped)return;
            }else{
                if(duplicate)existing->hid=1;else item.hid=1;
                SHChangeNotify(SHCNE_ATTRIBUTES,SHCNF_PATHW,p.c_str(),nullptr);
            }
        }
    }
    if(duplicate)return;
    folders[i].items.push_back(item);
}
static bool Ask(std::wstring& s, const std::wstring& prompt);
static bool ParseHexColor(std::wstring value, COLORREF& color) {
    if (!value.empty() && value[0] == L'#') value.erase(value.begin());
    if (value.size() != 6) return false; for (wchar_t ch : value) if (!iswxdigit(ch)) return false;
    wchar_t* end = 0; unsigned long v = wcstoul(value.c_str(), &end, 16);
    if (!end || *end) return false;
    color = RGB((v >> 16) & 255, (v >> 8) & 255, v & 255); return true;
}
static std::wstring HexColor(COLORREF c) { wchar_t b[16]; swprintf(b, 16, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c)); return b; }
static bool PickColor(COLORREF& color) { return ColorDialog(color); }
static void SetFolderColor(int i, bool manual) {
    COLORREF c = folders[i].customColor ? folders[i].color : (COLORREF)opt[12];
    if (manual) {
        std::wstring hex = HexColor(c);
        if (!Ask(hex, T(L"Цвет HEX (#RRGGBB)", L"HEX color (#RRGGBB)"))) return;
        if (!ParseHexColor(hex, c)) { UiBox(mainWnd, T(L"Введите цвет в формате #RRGGBB.", L"Enter a color in #RRGGBB format.").c_str(), L"Desktop Folders", MB_ICONWARNING); return; }
    } else if (!PickColor(c)) return;
    folders[i].color = c; folders[i].customColor = true; Refresh();
}
static bool Ask(std::wstring& s, const std::wstring& prompt = L"") {
    const std::wstring title = prompt.empty() ? T(L"Название", L"Name") : prompt;
    HWND d = CreateWindowExW(WS_EX_TOPMOST, L"DFAsk", title.c_str(), WS_CAPTION | WS_SYSMENU,
        GetSystemMetrics(SM_CXSCREEN) / 2 - S(160), GetSystemMetrics(SM_CYSCREEN) / 2 - S(60), S(320), S(120), 0, 0, 0, 0);
    HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", s.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(12), S(12), S(278), S(26), d, 0, 0, 0);
    UiMake(d, 4, L"OK", S(200), S(46), S(90), S(28), IDOK);
    SendMessageW(e, WM_SETFONT, (WPARAM)UiFont(), 1); SendMessageW(e, EM_SETLIMITTEXT, 40, 0);
    DarkTitle(d); ShowWindow(d, SW_SHOW); SetForegroundWindow(d); SetFocus(e); SendMessageW(e, EM_SETSEL, 0, -1);
    MSG m; int res = 0;
    while (!res && GetMessageW(&m, 0, 0, 0) > 0) {
        if (m.message == WM_APP + 1) res = m.wParam;
        else if (!IsDialogMessageW(d, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    wchar_t b[64]; GetWindowTextW(e, b, 64); DestroyWindow(d);
    if (res != IDOK || !*b) return false;
    s = b; for (auto& c : s) if (c < 32) c = L' ';
    return true;
}
static void Tray() {
    NOTIFYICONDATAW n{sizeof n, mainWnd, 1, NIF_ICON | NIF_MESSAGE | NIF_TIP, WM_APP, LoadIconW(GetModuleHandleW(0), MAKEINTRESOURCEW(1))};
    wcscpy(n.szTip, L"Desktop Folders"); Shell_NotifyIconW(NIM_DELETE, &n); if (opt[13]) Shell_NotifyIconW(NIM_ADD, &n);
}
static void Rebuild(); static const wchar_t* RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static void HelpWindow(); static void DeleteAllFolders(); static void RestartApp(); static void CheckUpdates(bool manual);
#include "settings.h"
static void HelpWindow() {
    HWND d = Dialog(T(L"Горячие клавиши и жесты", L"Shortcuts and gestures"), S(560), S(470));
    std::wstring t = ru ? L"Ctrl+Alt+F — поиск по всем ярлыкам (меняется в «Общие»)\nCtrl+Alt+H — скрыть или показать все папки\n\nЛКМ по папке — открыть или закрыть\nShift + ЛКМ — открыть ещё одну папку, не закрывая другие\nCtrl + ЛКМ — выделить несколько папок\nCtrl + рамка на столе — выделить папки рамкой\nПеретащить папку на другую — вложить; вытащить из панели — вернуть\nПКМ по папке или ярлыку — меню действий\nПеретащить ярлык в панели — изменить порядок или переложить\nПеретащить ярлык из панели на стол — вернуть на рабочий стол\nКлик по названию папки — переименовать, Enter / Esc\nКолесо мыши — прокрутка, печать в панели — фильтр\nEsc — закрыть панель"
        : L"Ctrl+Alt+F — search every shortcut (configurable in General)\nCtrl+Alt+H — hide or show all folders\n\nLMB on a folder — open or close\nShift + LMB — open another folder without closing others\nCtrl + LMB — select several folders\nCtrl + frame on the desktop — select folders\nDrag a folder onto another — nest it; drag it out of the panel — restore\nRMB on a folder or shortcut — actions\nDrag a shortcut in the panel — reorder or move\nDrag a shortcut from the panel to the desktop — return it\nClick the folder name — rename, Enter / Esc\nMouse wheel — scroll, typing in the panel — filter\nEsc — close the panel";
    HWND st = CreateWindowW(L"STATIC", t.c_str(), WS_CHILD | WS_VISIBLE, S(22), S(18), S(510), S(370), d, 0, 0, 0); SendMessageW(st, WM_SETFONT, (WPARAM)UiFont(), 1);
    UiMake(d, 4, L"OK", S(420), S(392), S(110), S(32), IDOK); Modal(d); DestroyWindow(d);
}
static void DeleteAllFolders() {
    if (UiBox(mainWnd, T(L"Удалить все папки с рабочего стола? Скрытые ярлыки вернутся на рабочий стол.", L"Delete all folders from the desktop? Hidden shortcuts return to the desktop.").c_str(), L"Desktop Folders", MB_YESNO) != IDYES) return;
    CloseAllPanels(); for (auto& f : folders) for (auto& it : f.items) if(!Release(it)){MessageBoxW(mainWnd,it.path.c_str(),L"Restore failed",MB_ICONERROR);return;}
    folders.clear(); selectedFolders.clear(); Save(); Rebuild();
}
static void RestartApp() {
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(0, exe, MAX_PATH); Save();
    ShellExecuteW(0, 0, exe, L"--restart", 0, SW_SHOWNORMAL); DestroyWindow(mainWnd);
}
static void Search() {
    CloseAllPanels();
    while (!folders.empty() && folders.back().parent <= -3) folders.pop_back();
    folders.push_back({0, 0, T(L"Поиск", L"Search"), {}, -1, -3});
    int x = GetSystemMetrics(SM_CXSCREEN) / 2, y = GetSystemMetrics(SM_CYSCREEN) / 5; OpenPanel((int)folders.size() - 1, {x, y, x, y});
}
static bool Remove(int i) {  // removes a folder with its subfolders and renumbers parents
    std::vector<Group> keep; std::vector<int> id(folders.size(), -1);
    for (int k = 0; k < (int)folders.size(); k++) {
        int a = k; while (a >= 0 && a != i) a = folders[a].parent;
        if (a >= 0) for (auto& it : folders[k].items) if (!Release(it)) return false;
        if (a < 0) { id[k] = keep.size(); keep.push_back(folders[k]); }
    }
    for (auto& g : keep) if (g.parent >= 0) g.parent = id[g.parent];
    folders = keep; return true;
}
static void AddDialog(int i) {
    static wchar_t buf[16384]; buf[0] = 0;
    std::wstring filter = T(L"Программы и ярлыки", L"Apps and shortcuts") + L'\0' + L"*.exe;*.lnk;*.url" + L'\0' + T(L"Все файлы", L"All files") + L'\0' + L"*.*" + L'\0';
    OPENFILENAMEW o{sizeof o}; o.hwndOwner = mainWnd; o.lpstrFilter = filter.c_str(); o.lpstrFile = buf; o.nMaxFile = 16384;
    o.Flags = OFN_FILEMUSTEXIST | OFN_NODEREFERENCELINKS | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&o)) return;
    std::wstring dir = buf; wchar_t* f = buf + dir.size() + 1;
    if (!*f) AddPath(i, dir); else for (; *f; f += wcslen(f) + 1) AddPath(i, dir + L"\\" + f);
    Refresh(); OpenPanel(i, anchor);
}
static void EndRename(bool keep) {
    if (editGroup < 0) return; int g = editGroup, it = editItem; editGroup = -1; editItem = -1;
    std::wstring nm = editText; for (auto& c : nm) if (c < 32) c = L' ';
    if (keep && !nm.empty() && g < (int)folders.size()) { if (it >= 0 && it < (int)folders[g].items.size()) folders[g].items[it].title = nm; else folders[g].name = nm; Save(); if (g < (int)tiles.size() && tiles[g]) TilePaint(g); }
    if (open_ >= 0 && open_ < (int)folders.size()) Show();
}
static bool StartItemRename(int g, int item, int n) {
    (void)n; if (Dock()) return false; editGroup = g; editItem = item; editText = item >= 0 ? folders[g].items[item].title : folders[g].name; editAll = true; Show(); return true;
}
static void StartRename(int i) { editGroup = i; editItem = -1; editText = folders[i].name; editAll = true; Show(); }
static std::wstring ConfigFile(const std::wstring& dir, int n) { return dir + L"\\config" + (n ? std::to_wstring(n + 1) : L"") + L".txt"; }
#include "extras.h"
static void SetProfile(int n) {
    if (n == profile||n<0||n>=6||Actions::safe()) return;
    CloseAllPanels(); Save(); Boards::closeAll(); profile = n; cfg = ConfigFile(cfg.substr(0, cfg.find_last_of(L'\\')), n);
    if (!LoadFile(cfg) && !LoadFile(cfg + L".bak")) { folders = {{S(160), S(60), T(L"Новая папка", L"New folder"), {}}}; Save(); }
    DWORD v = n; if(portable)WritePrivateProfileStringW(L"App",L"Profile",std::to_wstring(n).c_str(),(DataRoot()+L"\\local.ini").c_str());else RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", L"Profile", REG_DWORD, &v, sizeof v);
    if(CopyFileW(cfg.c_str(),(cfg+L".before-1.0.0").c_str(),TRUE)){
        CopyFileW((cfg+L".views.ini").c_str(),(cfg+L".before-1.0.0.views.ini").c_str(),TRUE);Save();
    }
    StartHistory(); Rebuild(); Hotkeys(false); Tray(); Boards::restore();
}
static void Suggest(const std::wstring& p) {
    static std::wstring last; static bool asking = false; size_t d = p.find_last_of(L'.');
    if(!asking&&!Actions::safe()&&GetTickCount64()>=quietUntil&&p!=last&&d!=p.npos){
        DWORD a=GetFileAttributesW(p.c_str());
        if(a!=INVALID_FILE_ATTRIBUTES&&!(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_SYSTEM|FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_TEMPORARY))){
            for(auto& g:folders)if(g.parent==-1){
                auto key=L"Rule"+g.uid;
                auto mask=Boards::read(key,L"mask");
                if(mask.empty()||!Boards::matches(p,mask))continue;
                for(auto& it:g.items)if(!_wcsicmp(it.path.c_str(),p.c_str()))return;
                last=p;g.items.push_back({p,p.substr(p.find_last_of(L'\\')+1)});
                Changed();return;
            }
        }
    }
    if (asking || GetTickCount64() < quietUntil || !opt[19] || p == last || d == p.npos || (lstrcmpiW(p.c_str() + d, L".lnk") && lstrcmpiW(p.c_str() + d, L".url"))) return;
    last = p; asking = true; struct Done { bool& f; ~Done() { f = false; } } done{asking};
    std::wstring q = T(L"Новый ярлык на рабочем столе. Добавить в папку?\n", L"New desktop shortcut. Add it to a folder?\n") + p.substr(p.find_last_of(L'\\') + 1);
    if (UiBox(mainWnd, q.c_str(), L"Desktop Folders", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) != IDYES) return;
    HMENU m = CreatePopupMenu(); for (int k = 0; k < (int)folders.size(); k++) if (folders[k].parent > -3) AppendMenuW(m, 0, 1 + k, folders[k].name.c_str());
    POINT pt; GetCursorPos(&pt); int c = Popup(m, pt, mainWnd); DestroyMenu(m);
    if (c) { AddPath(c - 1, p); Changed(); }
}
static std::wstring lastSignature;
static std::wstring MonitorSignature() {  // layout changes only matter when a monitor or work area really changed
    std::wstring sig; EnumDisplayMonitors(0, 0, [](HMONITOR m, HDC, LPRECT, LPARAM l) -> BOOL {
        MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi); wchar_t b[160];
        swprintf(b, 160, L"%ld,%ld,%ld,%ld;%ld,%ld,%ld,%ld|", mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right, mi.rcMonitor.bottom, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom);
        *(std::wstring*)l += b; return TRUE; }, (LPARAM)&sig);
    return sig;
}
static void CheckFull() {
    HWND f = GetForegroundWindow(); bool full = false; wchar_t cn[40] = L""; DWORD pid = 0; RECT r; MONITORINFO m{sizeof m};
    if (opt[14] && f && f != GetShellWindow()) {
        GetClassNameW(f, cn, 40); GetWindowThreadProcessId(f, &pid); DWORD shellPid = 0; GetWindowThreadProcessId(GetShellWindow(), &shellPid);
        if (wcscmp(cn, L"Progman") && wcscmp(cn, L"WorkerW") && wcscmp(cn, L"Shell_TrayWnd") && wcscmp(cn, L"CabinetWClass") && pid != GetCurrentProcessId() && pid != shellPid && IsWindowVisible(f) && !(IsZoomed(f) && (GetWindowLongW(f, GWL_STYLE) & WS_THICKFRAME)) &&
            (GetWindowLongW(f, GWL_STYLE) & WS_CAPTION) != WS_CAPTION && GetWindowRect(f, &r) && GetMonitorInfoW(MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST), &m))
            full = r.left <= m.rcMonitor.left && r.top <= m.rcMonitor.top && r.right >= m.rcMonitor.right && r.bottom >= m.rcMonitor.bottom;
    }
    for (HWND t : tiles) if (t && !IsWindow(t)) { Log(L"Tiles were lost, rebuilding"); Rebuild(); break; }
    fullMon = full ? MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST) : 0; fullscr = full; Boards::sync(); if (full) CloseAllPanels();
    for (HWND t : tiles) if (t) ShowWindow(t, hidden || (full && MonitorFromWindow(t, MONITOR_DEFAULTTONEAREST) == fullMon) ? SW_HIDE : SW_SHOWNOACTIVATE);
}
static void Menu(HWND owner, int i) {
    HMENU m = CreatePopupMenu();
    auto add = [&](int id, const std::wstring& s, UINT fl = 0) { AppendMenuW(m, MF_STRING | fl, id, s.c_str()); };
    if (i >= 0) {
        add(1, T(L"Добавить ярлык…", L"Add shortcut…")); add(2, T(L"Переименовать", L"Rename")); add(10, T(L"Новая вложенная папка", L"New subfolder")); add(11, T(L"Сортировать по имени", L"Sort by name"));
        add(12, T(L"Сменить иконку…", L"Change icon…")); add(19, T(L"Цвет папки…", L"Folder color…")); add(40, T(L"Цвет HEX вручную…", L"Enter HEX color…"));
        HMENU st = CreatePopupMenu(); auto names = Themes(); names.insert(names.begin(), T(L"Как в настройках", L"Default"));
        for (int k = 0; k < 11; k++) AppendMenuW(st, MF_STRING | (folders[i].theme == k - 1 ? MF_CHECKED : 0), 20 + k, names[k].c_str());
        AppendMenuW(m, MF_POPUP, (UINT_PTR)st, T(L"Стиль папки", L"Folder style").c_str());
        HMENU sz = CreatePopupMenu(); const wchar_t* sn[] = {L"S", L"M", L"L", L"XL", ru ? L"Как ярлык" : L"Shortcut"};
        for (int k = 0; k < 5; k++) AppendMenuW(sz, MF_STRING | (folders[i].size == k ? MF_CHECKED : 0), 14 + k, sn[k]);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sz, T(L"Размер плитки", L"Tile size").c_str());
        add(13, T(L"Закрепить", L"Pin"), folders[i].pinned ? MF_CHECKED : 0); add(3, T(L"Удалить папку", L"Delete folder"));
        AppendMenuW(m, MF_SEPARATOR, 0, 0);
    }
    HMENU pm = CreatePopupMenu(); const std::wstring pn[] = {T(L"Повседневный", L"Everyday"), T(L"Игровой", L"Gaming"), T(L"Рабочий", L"Work"), T(L"Учёба",L"Study"), T(L"Стрим",L"Streaming"), T(L"Минимализм",L"Minimal")};
    for (int k = 0; k < 6; k++) AppendMenuW(pm, MF_STRING | (profile == k ? MF_CHECKED : 0), 50 + k, pn[k].c_str());
    AppendMenuW(m, MF_POPUP, (UINT_PTR)pm, T(L"Профиль стола", L"Desktop profile").c_str());
    if (i >= 0) { add(41, T(L"Сортировать по типу", L"Sort by type")); add(42, T(L"Сортировать по запуску", L"Sort by last launch"));
        add(43, T(L"Проявлять при наведении", L"Reveal on hover"), Rev(folders[i]) ? MF_CHECKED : 0); add(44, T(L"Только значки", L"Icon only"), Sz(folders[i]) == 4 && folders[i].size != 4 ? MF_CHECKED : 0); }
    ExtraMenu(m,i);
    add(4, T(L"Новая папка", L"New folder")); add(8, T(L"Поиск", L"Search")); add(9, T(L"Настройки…", L"Settings…")); add(7, T(L"Выход", L"Exit"));
    POINT p; GetCursorPos(&p); SetForegroundWindow(owner);
    int c = Popup(m, p, owner); DestroyMenu(m);
    if (c == 1) {
        wchar_t file[MAX_PATH] = L""; OPENFILENAMEW o{sizeof o}; o.hwndOwner = mainWnd; o.lpstrFile = file; o.nMaxFile = MAX_PATH;
        o.Flags = OFN_FILEMUSTEXIST | OFN_NODEREFERENCELINKS;
        if (GetOpenFileNameW(&o)) { AddPath(i, file); Changed(); }
    } else if (c == 2) { int vn = -1; if (open_ >= 0 && folders[i].parent >= 0) for (int q = 0; q < (int)view.size(); q++) if (view[q].g == i && view[q].i == -1) vn = q;
        if (vn < 0 || !StartItemRename(i, -1, vn)) { std::wstring n = folders[i].name; if (Ask(n)) { folders[i].name = n; Changed(); } } }
    else if (c == 3) {
        if (UiBox(mainWnd, T(L"Удалить папку? Файлы вернутся на рабочий стол.", L"Delete folder? Files return to the desktop.").c_str(), L"Desktop Folders", MB_YESNO | MB_ICONQUESTION) == IDYES) { Remove(i); Changed(); }
    } else if (c == 4) {
        std::wstring n = T(L"Новая папка", L"New folder");
        if (Ask(n)) { folders.push_back({S(160 + (int)folders.size() * 130) , S(60), n, {}}); Changed(); }
    } else if (c == 7) DestroyWindow(mainWnd);
    else if(c>=200)ExtraAction(c,i);
    else if (c >= 50 && c<56) SetProfile(c - 50);
    else if (c == 42) { auto& v = folders[i].items; std::stable_sort(v.begin(), v.end(), [](const Item& a, const Item& b) { return a.used > b.used; }); Refresh(); }
    else if (c == 43) { folders[i].reveal = !Rev(folders[i]); Changed(); }
    else if (c == 44) { folders[i].only = !(folders[i].only < 0 ? opt[17] : folders[i].only); Changed(); }
    else if (c == 41) {
        auto& v = folders[i].items; auto ext = [](const Item& a) { size_t d = a.path.find_last_of(L'.'); return d == a.path.npos ? std::wstring() : a.path.substr(d); };
        std::stable_sort(v.begin(), v.end(), [&](const Item& a, const Item& b) { return lstrcmpiW(ext(a).c_str(), ext(b).c_str()) < 0; }); Refresh();
    }
    else if (c == 8) Search();
    else if (c == 9) Settings();
    else if (c == 10) { std::wstring n = T(L"Новая папка", L"New folder"); if (Ask(n)) { folders.push_back({0, 0, n, {}, -1, i}); Changed(); } }
    else if (c == 11) { auto& v = folders[i].items; std::sort(v.begin(), v.end(), [](const Item& a, const Item& b) { return lstrcmpiW(a.title.c_str(), b.title.c_str()) < 0; }); Refresh(); }
    else if (c == 12) {
        wchar_t file[MAX_PATH] = L""; OPENFILENAMEW o{sizeof o}; o.hwndOwner = mainWnd; o.lpstrFile = file; o.nMaxFile = MAX_PATH; o.Flags = OFN_FILEMUSTEXIST;
        folders[i].icon = GetOpenFileNameW(&o) ? file : L""; Changed();
    } else if (c == 13) { folders[i].pinned = !folders[i].pinned; Changed(); }
    else if (c >= 14 && c <= 18) { folders[i].size = c - 14; Changed(); }
    else if (c == 19) SetFolderColor(i, false);
    else if (c == 40) SetFolderColor(i, true);
    else if (c >= 20 && c <= 30) { folders[i].theme = c - 21; Refresh(); }
}
static int Hit(LPARAM l) {
    if (Dock()) {
        if (side >= 2) {
            int x = GET_X_LPARAM(l) - dockPad, y = GET_Y_LPARAM(l);
            if (x < 0 || y < 0 || y >= dockCell) return -1;
            int slot = x / dockCell;
            if (dockBack && slot == 0) return -2;
            int n = viewOffset + slot - (dockBack ? 1 : 0);
            return n >= viewOffset && n < (int)view.size() && n < viewOffset + visibleRows ? n : -1;
        }
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l) - dockPad;
        if (x < 0 || x >= dockCell || y < 0) return -1;
        int slot = y / dockCell;
        if (dockBack && slot == 0) return -2;
        int n = viewOffset + slot - (dockBack ? 1 : 0);
        return n >= viewOffset && n < (int)view.size() && n < viewOffset + visibleRows ? n : -1;
    }
    int x = GET_X_LPARAM(l) - S(12), y = GET_Y_LPARAM(l) - S(HEAD);
    if (x < 0 || y < 0 || x >= S(CW * cols)) return -1;
    int n = viewOffset + y / S(CH) * cols + x / S(CW); return n < (int)view.size() && n < viewOffset + cols * visibleRows ? n : -1;
}
static HWND tipWnd; static std::wstring tipText;
static LRESULT CALLBACK TipProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); RECT r; GetClientRect(w, &r); HBRUSH b = CreateSolidBrush(RGB(36, 36, 42)); FillRect(dc, &r, b); DeleteObject(b);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(245, 245, 245)); SelectObject(dc, UiFont()); DrawTextW(dc, tipText.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE); EndPaint(w, &ps); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}
static void HideTip() { if (tipWnd) ShowWindow(tipWnd, SW_HIDE); }
static void ShowTip(const std::wstring& t, int x, int y) {
    if (!tipWnd) { WNDCLASSW c{}; c.lpfnWndProc = TipProc; c.hInstance = GetModuleHandleW(0); c.lpszClassName = L"DFTip"; RegisterClassW(&c);
        tipWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DFTip", L"", WS_POPUP, 0, 0, 10, 10, 0, 0, GetModuleHandleW(0), 0); DWORD rc = 2; DwmSetWindowAttribute(tipWnd, 33, &rc, sizeof rc); }
    tipText = t; HDC dc = GetDC(tipWnd); HGDIOBJ o = SelectObject(dc, UiFont()); RECT r{}; DrawTextW(dc, t.c_str(), -1, &r, DT_CALCRECT | DT_SINGLELINE); SelectObject(dc, o); ReleaseDC(tipWnd, dc);
    SetWindowPos(tipWnd, HWND_TOPMOST, x, y, r.right + S(24), r.bottom + S(14), SWP_NOACTIVATE | SWP_SHOWWINDOW); InvalidateRect(tipWnd, 0, TRUE);
}
static void ActivateItem(int n) {
    if (n < 0 || n >= (int)view.size()) return; Ref r = view[n];
    if (r.i < 0) { open_ = r.g; query.clear(); viewOffset = 0; hoverZone = -1; Show(); return; }
    Item& it = folders[r.g].items[r.i]; it.used = _time64(0); Boards::remember(it.path); Save(); std::wstring path = it.path; ClosePanel();
    if ((INT_PTR)ShellExecuteW(0, 0, path.c_str(), 0, 0, SW_SHOWNORMAL) <= 32) { Log(L"Launch failed: " + path); UiBox(mainWnd, (T(L"Не удалось открыть:\n", L"Cannot open:\n") + path).c_str(), L"Desktop Folders", MB_ICONWARNING); }
}
#define DF_REPO L"qveske/DesktopFolders"  /* GitHub repository whose releases carry the installer */
static bool VersionParts(std::wstring text,int* v){
    if(!text.empty()&&(text[0]==L'v'||text[0]==L'V'))text.erase(0,1);
    size_t i=0;
    auto number=[&](int& n){
        n=0;size_t start=i;
        while(i<text.size()&&text[i]>=L'0'&&text[i]<=L'9'){
            if(i-start>=7)return false;
            n=10*n+(text[i++]-L'0');
        }
        return i>start;
    };
    for(int k=0;k<3;k++){
        if(k&&(i>=text.size()||text[i++]!=L'.'))return false;
        if(!number(v[k]))return false;
    }
    v[3]=2;v[4]=0;if(i==text.size())return true;
    if(text.compare(i,6,L"-beta.")==0){v[3]=0;i+=6;}
    else if(text.compare(i,4,L"-rc.")==0){v[3]=1;i+=4;}
    else return false;
    return number(v[4])&&i==text.size();
}
static bool NewerThan(const std::wstring& tag,const std::wstring& current=DF_VERSION){
    int a[5],b[5];if(!VersionParts(tag,a)||!VersionParts(current,b))return false;
    for(int k=0;k<5;k++)if(a[k]!=b[k])return a[k]>b[k];
    return false;
}
static DWORD WINAPI UpdateThread(LPVOID manual) {
    const bool beta=(INT_PTR(manual)&2)!=0;
    HINTERNET ses = WinHttpOpen(L"DesktopFolders/" DF_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0), con = ses ? WinHttpConnect(ses, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0) : 0;
    HINTERNET req = con ? WinHttpOpenRequest(con, L"GET", beta?L"/repos/" DF_REPO L"/releases?per_page=20":L"/repos/" DF_REPO L"/releases/latest", 0, 0, 0, WINHTTP_FLAG_SECURE) : 0; std::string body;
    if (req && WinHttpSendRequest(req, L"Accept: application/vnd.github+json\r\n", (DWORD)-1, 0, 0, 0, 0) && WinHttpReceiveResponse(req, 0)) { DWORD n = 0; char buf[4096]; while (WinHttpReadData(req, buf, sizeof buf, &n) && n) {body.append(buf,n);if(body.size()>4194304){body.clear();break;}} }
    if (req) WinHttpCloseHandle(req); if (con) WinHttpCloseHandle(con); if (ses) WinHttpCloseHandle(ses);
    // GitHub may include JSON whitespace outside string literals.
    bool quoted=false,escaped=false;size_t out=0;
    for(char ch:body){
        if(!quoted&&(ch==' '||ch=='\t'||ch=='\n'||ch=='\r'))continue;
        body[out++]=ch;
        if(escaped){escaped=false;continue;}
        if(quoted&&ch=='\\')escaped=true;
        if(ch=='"')quoted=!quoted;
    }
    body.resize(out);
    auto field = [&](const char* key, size_t from) { std::string k = std::string("\"") + key + "\":\""; size_t a = body.find(k, from); if (a == std::string::npos) return std::string(); a += k.size(); return body.substr(a, body.find('"', a) - a); };
    std::string tag = field("tag_name", 0), url, sha; for (size_t p = 0; (p = body.find("\"browser_download_url\":\"", p)) != std::string::npos; p += 10) { std::string u = field("browser_download_url", p); if (u.find("Setup") != std::string::npos && u.size() > 4 && u.compare(u.size() - 4, 4, ".exe") == 0) url = u; else if (u.find("Setup") != std::string::npos && u.size() > 7 && u.compare(u.size() - 7, 7, ".sha256") == 0) sha = u; }
    if(beta){
        std::wstring newest=L"0.0.0";
        for(size_t p=0;(p=body.find("\"tag_name\":\"",p))!=body.npos;p+=11){
            auto raw=field("tag_name",p);std::wstring candidate(raw.begin(),raw.end());
            if(NewerThan(candidate,newest))newest=candidate;
        }
        tag=newest==L"0.0.0"?"":std::string(newest.begin(),newest.end());
        url.clear();sha.clear();
    }
    auto* res = new std::wstring(std::wstring(tag.begin(), tag.end()) + L"|" + std::wstring(url.begin(), url.end()) + L"|" + std::wstring(sha.begin(), sha.end())); PostMessageW(mainWnd, WM_APP + 8, (WPARAM)manual, (LPARAM)res); return 0;
}
static bool FileSha256(const std::wstring& path, std::string& hex) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (f == INVALID_HANDLE_VALUE) return false;
    HCRYPTPROV prov = 0; HCRYPTHASH h = 0; bool ok = false;
    if (CryptAcquireContextW(&prov, 0, 0, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) && CryptCreateHash(prov, CALG_SHA_256, 0, 0, &h)) {
        static BYTE buf[65536]; DWORD n = 0; ok = true; while (ReadFile(f, buf, sizeof buf, &n, 0) && n) if (!CryptHashData(h, buf, n, 0)) { ok = false; break; }
        BYTE d[32]; DWORD len = 32; hex.clear();
        if (ok && CryptGetHashParam(h, HP_HASHVAL, d, &len, 0) && len == 32) { char t[3]; for (int k = 0; k < 32; k++) { sprintf(t, "%02x", d[k]); hex += t; } } else ok = false;
    }
    if (h) CryptDestroyHash(h); if (prov) CryptReleaseContext(prov, 0); CloseHandle(f); return ok;
}
static void CheckUpdates(bool manual) { HANDLE h = CreateThread(0, 0, UpdateThread, (LPVOID)(INT_PTR)(int(manual)+(Actions::setting(L"Beta")==L"1"?2:0)), 0, 0); if (h) CloseHandle(h); }
static int ZoneAt(HWND w, LPARAM lp) {  // 0 title, 1 plus, 2 back, 10 + n item
    if (open_ < 0 || open_ >= (int)folders.size()) return -1; RECT cr; GetClientRect(w, &cr); int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    if (!Dock() && y < S(HEAD)) { const Group& f = folders[open_]; if (f.parent > -3) { if (x > cr.right - S(50)) return 1; if (x < S(50)) return f.parent >= 0 ? 2 : -1; if (query.empty()) return 0; } return -1; }
    if (Dock() && view.empty() && !dockBack) return 1;
    int n = Hit(lp); if (n == -2) return 2; return n >= 0 ? 10 + n : -1;
}
static LRESULT CALLBACK Proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    static POINT start; static RECT orig; static bool moved;
    wchar_t cls[16]; GetClassNameW(w, cls, 16);
    if (!wcscmp(cls, L"DFPanel")) for (int k = 0; k < (int)slots.size(); k++) if (PanelOf(k) == w) { Select(k); break; }
    if (editGroup >= 0 && !wcscmp(cls, L"DFPanel")) {  // typing goes into the drawn rename field
        if (msg == WM_CHAR) {
            if (wp == VK_RETURN) { EndRename(true); return 0; } if (wp == VK_ESCAPE) { EndRename(false); return 0; }
            if (wp == VK_BACK) { if (editAll) editText.clear(); else if (!editText.empty()) editText.pop_back(); editAll = false; }
            else if (wp >= 32 && editText.size() < 40) { if (editAll) editText.clear(); editAll = false; editText += (wchar_t)wp; }
            Show(); return 0;
        }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { EndRename(false); return 0; }
        if (msg == WM_KEYDOWN && wp == 'V' && GetKeyState(VK_CONTROL) < 0 && OpenClipboard(w)) {
            if (HANDLE hd = GetClipboardData(CF_UNICODETEXT)) if (const wchar_t* t = (const wchar_t*)GlobalLock(hd)) { if (editAll) editText.clear(); editAll = false; for (; *t && editText.size() < 40; t++) if (*t >= 32) editText += *t; GlobalUnlock(hd); }
            CloseClipboard(); Show(); return 0;
        }
        if (msg == WM_LBUTTONDOWN) EndRename(true);
    }
    if (msg == WM_TIMER && wp == 42 && !wcscmp(cls, L"DFPanel")) {
        KillTimer(w, 42);
        if (hoverZone >= 10 && hoverZone - 10 < (int)view.size()) { Ref r = view[hoverZone - 10]; std::wstring t = r.i >= 0 ? folders[r.g].items[r.i].title : folders[r.g].name; POINT c; GetCursorPos(&c); if (Dock() || t.size() > 11) ShowTip(t, c.x + S(12), c.y + S(22)); }
        return 0;
    }
    if (msg == WM_KEYDOWN && !wcscmp(cls, L"DFPanel") && editGroup < 0 && !view.empty() && (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN)) {
        const bool dk = Dock(); const int dn = (wp == VK_LEFT || wp == VK_UP) ? -1 : 1, stp = (!dk && (wp == VK_UP || wp == VK_DOWN)) ? cols * dn : dn;
        int n = hoverZone >= 10 ? hoverZone - 10 : -1; n = n < 0 ? viewOffset : max(0, min((int)view.size() - 1, n + stp));
        if (!dk) { while (n < viewOffset) viewOffset = max(0, viewOffset - cols); while (n >= viewOffset + cols * visibleRows) viewOffset += cols; }
        else { if (n < viewOffset) viewOffset = n; else if (n >= viewOffset + visibleRows) viewOffset = n - visibleRows + 1; }
        hoverZone = 10 + n; HideTip(); Show(); return 0;
    }
    if (msg == WM_CHAR && wp == VK_RETURN && !wcscmp(cls, L"DFPanel") && editGroup < 0 && hoverZone >= 10 && query.empty()) { ActivateItem(hoverZone - 10); return 0; }
    if (msg == WM_TIMER && wp == 41 && !wcscmp(cls, L"DFPanel")) {
        KillTimer(w, 41); iconsPending = false; iconDeadline = GetTickCount64() + 60;
        if (open_ >= 0) { Paint(panel, open_, true, at.x, at.y, full.cx, full.cy); Present(); }
        iconDeadline = 0; if (iconsPending) SetTimer(w, 41, 15, 0); return 0;
    }
    bool tile = !wcscmp(cls, L"DFTile"), isPanel = !wcscmp(cls, L"DFPanel");
    int i = tile ? (int)GetWindowLongPtrW(w, GWLP_USERDATA) : open_;
    if(w==activeDropOwner&&((msg==WM_ACTIVATE&&LOWORD(wp)==WA_INACTIVE)||
        (msg==WM_ACTIVATEAPP&&!wp)||(msg==WM_SIZE&&wp==SIZE_MINIMIZED)||
        (msg==WM_SHOWWINDOW&&!wp)||msg==WM_DESTROY||msg==WM_CANCELMODE))EndMenu();
    if (msg == WM_MEASUREITEM) { MeasureItem((MEASUREITEMSTRUCT*)lp); return TRUE; }
    if (msg == WM_DRAWITEM) { auto d = (DRAWITEMSTRUCT*)lp; if (d->CtlType == ODT_MENU) DrawItem(d); else UiDraw(d); return TRUE; }
    if (msg == WM_COMMAND && lp && HIWORD(wp) == BN_CLICKED) {UiClick((HWND)lp);if(!IsWindow(w))return 0;}
    if (msg == WM_ERASEBKGND && !wcscmp(cls, L"DFSet")) {
        RECT r{}; GetClientRect(w, &r);
        FillRect((HDC)wp, &r, Back());
        return 1;
    }
    if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN || msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX) {
        HDC dc = (HDC)wp;
        if (w == setWnd) {
            SetTextColor(dc, RGB(232, 238, 250));
            SetBkColor(dc, RGB(24, 30, 46));
            // Use a real dark brush for static labels. A hollow brush caused bright text
            // to be painted over the default white control background on some Windows builds.
            return (LRESULT)Back();
        }
        SetTextColor(dc, RGB(240, 242, 250)); SetBkColor(dc, RGB(32, 32, 32));
        return (LRESULT)Back();
    }
    if (!wcscmp(cls, L"DFAsk")) {
        if (msg == WM_CLOSE || (msg == WM_COMMAND && HIWORD(wp) == BN_CLICKED && LOWORD(wp) < 1000)) { PostMessageW(0, WM_APP + 1, msg == WM_CLOSE ? IDCANCEL : LOWORD(wp), 0); return 0; }
    } else if (tile) {
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursorW(0, IDC_HAND)); return TRUE; }
        if (msg == WM_MOUSEMOVE && GetCapture() != w && (hov != i || ldir < 0)) {
            if (hov != i) { int o = hov; hov = i; lvl = 0; if (o >= 0 && o < (int)tiles.size() && tiles[o]) { KillTimer(tiles[o], 2); TilePaint(o); } }
            ldir = 1; TRACKMOUSEEVENT te{sizeof te, TME_LEAVE, w, 0}; TrackMouseEvent(&te); SetTimer(w, 2, 30, 0);
        }
        if (msg == WM_MOUSELEAVE && hov == i) { ldir = -1; hold = 12; SetTimer(w, 2, 30, 0); return 0; }
        if (msg == WM_TIMER) {
            if (hov != i) KillTimer(w, 2);
            else if (ldir < 0 && hold > 0) hold--;
            else { lvl = max(0.f, min(1.f, lvl + .2f * ldir)); TilePaint(i); if (lvl <= 0 || lvl >= 1) KillTimer(w, 2); }
            return 0;
        }
        static std::vector<int> dragIds; static std::vector<POINT> dragOrigins;
        static bool modifierSelection = false; static int groupDx = 0, groupDy = 0;
        if (msg == WM_LBUTTONDOWN) {
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            modifierSelection = ctrl || shift;
            if (ctrl) {
                auto it = std::find(selectedFolders.begin(), selectedFolders.end(), i);
                if (it == selectedFolders.end()) selectedFolders.push_back(i); else selectedFolders.erase(it);
                selectionAnchor = i;
                RefreshSelection();
                if (!IsFolderSelected(i)) { pressed = -1; return 0; }
            } else if (shift) {
                int from = selectionAnchor >= 0 ? selectionAnchor : i;
                selectedFolders.clear();
                for (int k = min(from, i); k <= max(from, i); ++k)
                    if (k < (int)folders.size() && folders[k].parent == -1) selectedFolders.push_back(k);
                RefreshSelection();
            } else if (!IsFolderSelected(i)) {
                selectedFolders.assign(1, i); selectionAnchor = i; RefreshSelection();
            }
            GetCursorPos(&start); GetWindowRect(w, &orig); moved = false;
            dragIds.clear(); dragOrigins.clear();
            for (int k : selectedFolders) if (k >= 0 && k < (int)folders.size() && folders[k].parent == -1 && !folders[k].pinned) {
                dragIds.push_back(k); dragOrigins.push_back({folders[k].x, folders[k].y});
            }
            if (dragIds.empty()) { dragIds.push_back(i); dragOrigins.push_back({folders[i].x, folders[i].y}); }
            groupDx = groupDy = 0; pressed = i; TilePaint(i); SetCapture(w); return 0;
        }
        if (msg == WM_MOUSEMOVE && GetCapture() == w) {
            POINT p; GetCursorPos(&p); int dx = p.x - start.x, dy = p.y - start.y;
            if (!folders[i].pinned && (moved || abs(dx) + abs(dy) > S(5))) {
                if (!moved) { pressed = -1; KillTimer(w, 2); hov = -1; CloseAllPanels(); }
                moved = true; groupDx = dx; groupDy = dy;
                for (size_t q = 0; q < dragIds.size(); ++q) {
                    int k = dragIds[q]; if (k >= 0 && k < (int)tiles.size() && tiles[k])
                        SetWindowPos(tiles[k], 0, dragOrigins[q].x + dx, dragOrigins[q].y + dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                }
            }
            return 0;
        }
        if (msg == WM_LBUTTONUP && GetCapture() == w) {
            ReleaseCapture(); pressed = -1;
            if (modifierSelection && !moved) { for (int k : selectedFolders) if (k >= 0 && k < (int)tiles.size() && tiles[k]) TilePaint(k); return 0; }
            if (moved) {
                if (dragIds.size() > 1) {
                    // Validate the proposed group positions together. Temporarily
                    // update the model so collision checks see the whole moved group.
                    for (size_t q = 0; q < dragIds.size(); ++q) {
                        int k = dragIds[q]; folders[k].x = dragOrigins[q].x + groupDx; folders[k].y = dragOrigins[q].y + groupDy;
                    }
                    bool valid = true;
                    for (int k : dragIds) if (!PositionFree(k, folders[k].x, folders[k].y, (int)folders.size())) { valid = false; break; }
                    if (!valid) {
                        for (size_t q = 0; q < dragIds.size(); ++q) {
                            int k = dragIds[q]; folders[k].x = dragOrigins[q].x; folders[k].y = dragOrigins[q].y;
                            if (tiles[k]) SetWindowPos(tiles[k], 0, folders[k].x, folders[k].y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                        }
                    }
                    for (int k : dragIds) if (k >= 0 && k < (int)tiles.size() && tiles[k]) TilePaint(k);
                    Save(); moved = false; return 0;
                }
                POINT at_; GetCursorPos(&at_);
                for (int j = 0; j < (int)tiles.size(); j++) { RECT t;
                    if (j != i && tiles[j] && GetWindowRect(tiles[j], &t) && PtInRect(&t, at_)) { folders[i].parent = j; Changed(); return 0; } }
                RECT r; GetWindowRect(w, &r); int x = r.left, y = r.top;
                if (opt[8] || !PositionFree(i, x, y, (int)folders.size())) {
                    if (Place(i, x, y, (int)folders.size())) SetWindowPos(w, 0, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                    else { x = orig.left; y = orig.top; SetWindowPos(w, 0, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
                }
                folders[i].x = x; folders[i].y = y; Save();
            }
            else if (open_ == i) ClosePanel(); else { RECT r; GetWindowRect(w, &r); OpenPanel(i, r, (GetKeyState(VK_SHIFT) & 0x8000) != 0); }
            moved = false; return 0;
        }
        if (msg == WM_RBUTTONUP) { ClosePanel(); Menu(w, i); return 0; }
    } else if (isPanel && msg == WM_TIMER) { Animate(); return 0;
    } else if (isPanel && i >= 0) {
        if (msg == WM_MOUSEWHEEL) { bool pg = opt[18] && !Dock(); int page = Dock() ? 1 : pg ? cols * visibleRows : cols; int mx = max(0, pg ? ((int)view.size() - 1) / page * page : (((int)view.size() + page - 1) / page - visibleRows) * page); viewOffset = max(0, min(mx, viewOffset + (GET_WHEEL_DELTA_WPARAM(wp) < 0 ? page : -page))); Show(); return 0; }
        if (msg == WM_CHAR && wp == VK_RETURN && !query.empty() && !view.empty() && view[0].i >= 0) {
            Item& it = folders[view[0].g].items[view[0].i]; it.used = _time64(0); Boards::remember(it.path); Save(); std::wstring path = it.path; ClosePanel();
            if ((INT_PTR)ShellExecuteW(0, 0, path.c_str(), 0, 0, SW_SHOWNORMAL) <= 32) { Log(L"Launch failed: " + path); UiBox(mainWnd, (T(L"Не удалось открыть:\n", L"Cannot open:\n") + path).c_str(), L"Desktop Folders", MB_ICONWARNING); }
            return 0;
        }
        if (msg == WM_CHAR && (wp >= 32 || wp == VK_BACK)) { if (wp != VK_BACK) query += (wchar_t)wp; else if (!query.empty()) query.pop_back(); viewOffset = 0; Show(); return 0; }
        if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) { DWORD pid = 0; if ((HWND)lp) GetWindowThreadProcessId((HWND)lp, &pid); if (pid != GetCurrentProcessId()) AutoCollapse(); }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) ClosePanel();
        static int from = -1; static bool drag; static POINT down;
        if (msg == WM_LBUTTONDOWN) { from = query.empty() ? Hit(lp) : -1; drag = false; down = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; SetCapture(w); return 0; }
        if (msg == WM_MOUSEMOVE && GetCapture() != w) {
            int z = ZoneAt(w, lp); TRACKMOUSEEVENT te{sizeof te, TME_LEAVE, w, 0}; TrackMouseEvent(&te);
            if (z != hoverZone) { hoverZone = z; HideTip(); KillTimer(w, 42); if (z >= 10) SetTimer(w, 42, 520, 0); Paint(panel, open_, true, at.x, at.y, full.cx, full.cy); Present(); }
        }
        if (msg == WM_MOUSELEAVE && hoverZone != -1) { HideTip(); KillTimer(w, 42); hoverZone = -1; Paint(panel, open_, true, at.x, at.y, full.cx, full.cy); Present(); return 0; }
        if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) { POINT c; GetCursorPos(&c); ScreenToClient(w, &c); if (ZoneAt(w, MAKELPARAM(c.x, c.y)) >= 0) { SetCursor(LoadCursorW(0, IDC_HAND)); return TRUE; } }
        if (msg == WM_MOUSEMOVE && GetCapture() == w && from >= 0 && abs(GET_X_LPARAM(lp) - down.x) + abs(GET_Y_LPARAM(lp) - down.y) > S(8)) {
            drag = true; SetCursor(LoadCursorW(0, IDC_SIZEALL)); return 0;
        }
        if (msg == WM_LBUTTONUP) {
            ReleaseCapture();
            if (drag) {  // reorder, or drop onto a subfolder
                drag = false; int to = Hit(lp);
                if (from >= 0 && from < (int)view.size() && view[from].i < 0) {
                    POINT c; GetCursorPos(&c); RECT pr; GetWindowRect(w, &pr);
                    if (!PtInRect(&pr, c)) {
                        int g = view[from].g, target = -1;
                        for (int j = 0; j < (int)tiles.size(); j++) { RECT t; if (j != g && tiles[j] && GetWindowRect(tiles[j], &t) && PtInRect(&t, c)) target = j; }
                        folders[g].parent = target; folders[g].x = c.x - S(40); folders[g].y = c.y - S(40); Changed();
                    } else if (to >= 0 && to < (int)view.size() && view[to].i == -1 && view[to].g != view[from].g) {
                        int a = view[to].g; while (a >= 0 && a != view[from].g) a = folders[a].parent;
                        if (a < 0) { folders[view[from].g].parent = view[to].g; Save(); Show(); }
                    }
                    return 0;
                }
                if (from >= (int)view.size() || view[from].i < 0) return 0;
                Ref a = view[from]; auto& sourceItems = folders[a.g].items;
                if (to < 0) {
                    POINT drop; GetCursorPos(&drop); HWND list = DesktopListView(); HWND under = WindowFromPoint(drop);
                    HWND desktopView = list ? GetParent(list) : 0; HWND desktopHost = desktopView ? GetParent(desktopView) : 0;
                    wchar_t underClass[32] = L""; if (under) GetClassNameW(under, underClass, 32);
                    bool onFolderSurface = !wcscmp(underClass, L"DFTile") || !wcscmp(underClass, L"DFPanel");
                    bool onDesktop = list && !onFolderSurface && (under == list || IsChild(list, under) || under == desktopView || under == desktopHost);
                    if (onDesktop) {
                        Item it = sourceItems[a.i];
                        if ((it.hid || In(it.path, Storage())) ? Release(sourceItems[a.i]) : (DesktopOrigin(it.path)||!PutOnDesktop(it.path, it.title).empty())) { sourceItems.erase(sourceItems.begin() + a.i); Save(); Show(); }
                    }
                    return 0;
                }
                if (to == from) return 0;
                Ref b = view[to]; Item it = sourceItems[a.i];
                if (b.i < 0) { sourceItems.erase(sourceItems.begin() + a.i); folders[b.g].items.push_back(it); }
                else if (a.g == b.g) { sourceItems.erase(sourceItems.begin() + a.i); folders[a.g].items.insert(folders[a.g].items.begin() + b.i, it); }
                Save(); if (tiles[a.g]) TilePaint(a.g); Show(); return 0;
            }
            RECT r; GetClientRect(w, &r); int n = Hit(lp);
            if (Dock() && n == -2 && folders[i].parent >= 0) { open_ = folders[i].parent; query.clear(); viewOffset = 0; hoverZone = -1; Show(); return 0; }
            if (!Dock() && GET_Y_LPARAM(lp) < S(HEAD) && GET_X_LPARAM(lp) < S(50) && folders[i].parent >= 0) { open_ = folders[i].parent; query.clear(); viewOffset = 0; hoverZone = -1; Show(); return 0; }
            else if (!Dock() && GET_Y_LPARAM(lp) < S(HEAD) && GET_X_LPARAM(lp) > S(50) && GET_X_LPARAM(lp) < r.right - S(50) && query.empty()) {
                if (folders[i].parent > -3) StartRename(i);
            }
            else if (!Dock() && GET_Y_LPARAM(lp) < S(HEAD) && GET_X_LPARAM(lp) > r.right - S(50)) { ClosePanel(); AddDialog(i); }
            else if (Dock() && view.empty() && !dockBack) { ClosePanel(); AddDialog(i); }
            else if (n >= 0 && view[n].i < 0) { open_ = view[n].g; query.clear(); viewOffset = 0; hoverZone = -1; Show(); }
            else if (n >= 0) {
                Item& used = folders[view[n].g].items[view[n].i]; used.used = _time64(0); Boards::remember(used.path); Save(); std::wstring p = used.path; if (opt[4] && !folders[i].pinned) ClosePanel();
                if ((INT_PTR)ShellExecuteW(0, 0, p.c_str(), 0, 0, SW_SHOWNORMAL) <= 32)
                    Log(L"Launch failed: " + p), UiBox(mainWnd, (T(L"Не удалось открыть:\n", L"Cannot open:\n") + p).c_str(), L"Desktop Folders", MB_ICONWARNING);
            }
            return 0;
        }
        if (msg == WM_RBUTTONUP) {
            RECT cr; GetClientRect(w, &cr);
            if (!Dock() && GET_Y_LPARAM(lp) < S(HEAD) && GET_X_LPARAM(lp) > cr.right - S(50)) { ClosePanel(); Menu(mainWnd, i); return 0; }
            int n = Hit(lp); if (n < 0) return 0;
            Ref r = view[n];
            if (r.i < 0) { Menu(mainWnd, r.g); return 0; }
            HMENU m = CreatePopupMenu(), to = CreatePopupMenu();
            auto add = [&](int id, const std::wstring& s) { AppendMenuW(m, 0, id, s.c_str()); };
            add(5, T(L"Открыть расположение файла", L"Open file location")); add(6, T(L"Запуск от имени администратора", L"Run as administrator")); add(7, T(L"В начало (избранное)", L"Pin to start")); add(1, T(L"Переименовать", L"Rename")); add(3, T(L"Сдвинуть влево", L"Move left")); add(4, T(L"Сдвинуть вправо", L"Move right"));
            for (int g = 0; g < (int)folders.size(); g++) if (g != r.g && folders[g].parent > -3) AppendMenuW(to, 0, 100 + g, folders[g].name.c_str());
            AppendMenuW(m, MF_POPUP, (UINT_PTR)to, T(L"Переместить в", L"Move to").c_str()); add(2, T(L"Убрать из папки", L"Remove"));
            POINT p; GetCursorPos(&p); int c = Popup(m, p, w); DestroyMenu(m);
            auto& v = folders[r.g].items; int k = r.i;
            if (c == 5) ShellExecuteW(0, 0, L"explorer.exe", (L"/select,\"" + v[k].path + L"\"").c_str(), 0, SW_SHOWNORMAL);
            else if (c == 6) ShellExecuteW(0, L"runas", v[k].path.c_str(), 0, 0, SW_SHOWNORMAL);
            else if (c == 1) { if (!StartItemRename(r.g, k, n)) { std::wstring s = v[k].title; ClosePanel(); if (Ask(s)) { v[k].title = s; Refresh(); } } }
            else if (c) {
                if (c == 7) std::rotate(v.begin(), v.begin() + k, v.begin() + k + 1);
                if (c == 3 && k > 0) std::swap(v[k], v[k - 1]);
                if (c == 4 && k + 1 < (int)v.size()) std::swap(v[k], v[k + 1]);
                if (c >= 100) folders[c - 100].items.push_back(v[k]);
                if (c == 2 && !Release(v[k])) return 0;  // keep the entry if the file could not be moved back
                if (c == 2 || c >= 100) v.erase(v.begin() + k);
                Refresh();
            }
            return 0;
        }
    } else if (w == mainWnd) {
        if (msg == WM_APP && (lp == WM_RBUTTONUP || lp == WM_LBUTTONUP)) { Menu(w, -1); return 0; }
        if(msg==WM_APP+10){
            POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            auto rects=DesktopIconRects();if(rects.empty()&&ListMsg(DesktopListView(),LVM_GETITEMCOUNT,0,0))return 0;
            for(auto& r:rects)if(PtInRect(&r,pt))return 0;
            PostMessageW(w,WM_HOTKEY,1,0);return 0;
        }
        if(msg==WM_TIMER&&wp==62){
            CpuSample();TrimIcons(192);static bool autoHidden=false;LASTINPUTINFO info{sizeof info};
            if(!Actions::presenting&&GetLastInputInfo(&info)){
                DWORD idle=GetTickCount()-info.dwTime;
                if(autoHidden&&(!opt[22]||idle<60000)){if(hidden)SendMessageW(w,WM_HOTKEY,1,0);autoHidden=false;}
                else if(opt[22]&&idle>=60000&&!hidden&&!setWnd&&!fullscr){SendMessageW(w,WM_HOTKEY,1,0);autoHidden=true;}
            }return 0;
        }
        if (msg == WM_HOTKEY) {
            if(wp==4){Actions::present(!Actions::presenting);return 0;}
            if(Actions::presenting&&wp==1){Actions::present(false);return 0;}
            if (wp == 3){ ExtraAction(208,-1);return 0; }if (wp == 0) Search(); else { hidden = !hidden; Boards::sync(); if (hidden) CloseAllPanels(); for (HWND t : tiles) if (t) ShowWindow(t, hidden || fullscr ? SW_HIDE : SW_SHOWNOACTIVATE); } return 0; }
        if(msg==WM_POWERBROADCAST && wp==PBT_APMRESUMEAUTOMATIC){SetTimer(w,30,1200,0);PostMessageW(w,taskbarMsg,0,0);}
        if (msg == WM_DISPLAYCHANGE || (msg == WM_SETTINGCHANGE && (wp == SPI_SETWORKAREA || wp == 0x009E))) {
            KillTimer(w, 30); KillTimer(w, 31); SetTimer(w, 30, 1200, 0); return 0;
        }
        if (msg == WM_TIMER && (wp == 30 || wp == 31)) {
            KillTimer(w, (UINT_PTR)wp);
            std::wstring sig = MonitorSignature(); if (sig != lastSignature) { Layout(lastSignature,false); lastSignature = sig; Layout(sig,true); Rebuild(); Save(); }
            if (wp == 30) SetTimer(w, 31, 700, 0);
            return 0;
        }
        if (msg == WM_APP + 4) {
            PIDLIST_ABSOLUTE* ids; LONG ev; HANDLE lock = SHChangeNotification_Lock((HANDLE)wp, (DWORD)lp, &ids, &ev);
            wchar_t path[MAX_PATH] = L""; if (lock) { SHGetPathFromIDListW(ids[0], path); SHChangeNotification_Unlock(lock); }
            if (*path && In(path, Dir(CSIDL_DESKTOPDIRECTORY))) Suggest(path);
            return 0;
        }
        if (msg == WM_APP + 2) { Settings(); SetForegroundWindow(setWnd); return 0; }
        if (msg == WM_APP + 6) { AutoCollapse(); return 0; }
        if (msg == WM_APP + 5 || (msg == WM_APP + 3 && wp == ABN_FULLSCREENAPP)) {
            if (msg == WM_APP + 5) { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); if (pid != GetCurrentProcessId()) AutoCollapse(); } SetTimer(w, 9, 700, 0); return 0; }  // wait out transient windows
        if (msg == WM_TIMER && wp == 51) { KillTimer(w, 51); CheckUpdates(false); return 0; }
        if (msg == WM_APP + 8) {
            std::unique_ptr<std::wstring> res((std::wstring*)lp); std::vector<std::wstring> part(1); for (wchar_t ch : *res) { if (ch == L'|') part.emplace_back(); else part.back() += ch; } part.resize(3);
            std::wstring tag = part[0], url = part[1], shaUrl = part[2]; bool manual=(wp&1)!=0;
            if (tag.empty()) { if (manual) UiBox(mainWnd, T(L"Не удалось проверить обновления. Проверьте подключение к интернету.", L"Could not check for updates. Check your internet connection.").c_str(), L"Desktop Folders", MB_ICONWARNING); return 0; }
            if (!NewerThan(tag)) { if (manual) UiBox(mainWnd, T(L"У вас последняя версия.", L"You have the latest version.").c_str(), L"Desktop Folders", MB_ICONINFORMATION); return 0; }
            if(wp&2){
                if(!manual&&Boards::read(L"Update",L"skip")==tag)return 0;
                int answer=MessageBoxW(mainWnd,(tag+T(L" · Открыть страницу релиза? Нет — пропустить.",L" · Open release page? No skips this version.")).c_str(),L"Desktop Folders",MB_YESNOCANCEL);
                if(answer==IDYES)ShellExecuteW(0,L"open",(L"https://github.com/" DF_REPO L"/releases/tag/"+tag).c_str(),0,0,SW_SHOW);
                if(answer==IDNO)Boards::write(L"Update",L"skip",tag);
                return 0;
            }
            if(portable){ShellExecuteW(0,L"open",L"https://github.com/qveske/DesktopFolders/releases/latest",0,0,SW_SHOW);return 0;}
            if(!manual&&Boards::read(L"Update",L"skip")==tag)return 0;
            int decision=MessageBoxW(mainWnd, (T(L"Доступна новая версия: ", L"A new version is available: ") + tag + T(L"\n\nДа — установить, нет — пропустить версию, отмена — позже.", L"\n\nYes: install, No: skip version, Cancel: later.")).c_str(), L"Desktop Folders", MB_YESNOCANCEL);
            if(decision==IDNO)Boards::write(L"Update",L"skip",tag);
            if(decision!=IDYES)return 0;
            wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); std::wstring file = std::wstring(tmp) + L"DesktopFolders-Update.exe";
            bool started = false;
            std::wstring expected=L"https://github.com/" DF_REPO L"/releases/download/"+tag+L"/DesktopFolders-Setup-"+tag.substr(tag[0]==L'v');
            if (url==expected+L".exe" && shaUrl==expected+L".sha256") {
                std::wstring shaFile = std::wstring(tmp) + L"DesktopFolders-Update.sha256"; std::string want, got;
                if (URLDownloadToFileW(0, shaUrl.c_str(), shaFile.c_str(), 0, 0) == S_OK) { FILE* sf = _wfopen(shaFile.c_str(), L"rb"); if (sf) { char b[80] = {}; size_t n = fread(b, 1, 64, sf); fclose(sf); want.assign(b, n); } DeleteFileW(shaFile.c_str()); }
                for (auto& ch : want) ch = (char)tolower((unsigned char)ch);
                if (want.size() == 64 && URLDownloadToFileW(0, url.c_str(), file.c_str(), 0, 0) == S_OK && FileSha256(file, got)) {
                    if (got == want) { Save(); if(CopyFileW(cfg.c_str(),(cfg+L".pre-update").c_str(),FALSE))
                        started=(INT_PTR)ShellExecuteW(0,L"open",file.c_str(),0,0,SW_SHOWNORMAL)>32; }
                    else { DeleteFileW(file.c_str()); Log(L"Update rejected: checksum mismatch"); UiBox(mainWnd, T(L"Контрольная сумма скачанного файла не совпала. Установка отменена.", L"The downloaded file failed the checksum test. Installation cancelled.").c_str(), L"Desktop Folders", MB_ICONWARNING); started = true; }
                }
            }
            if (!started) ShellExecuteW(0, L"open", L"https://github.com/" DF_REPO L"/releases/latest", 0, 0, SW_SHOWNORMAL);  // no checksum available: let the user download it themselves
            return 0;
        }
        if (msg == WM_TIMER && wp == 50) {
            KillTimer(w, 50);
            int lang=MessageBoxW(w,L"Русский — Да / English — No / Skip — Cancel",L"Desktop Folders   ·   1 / 4",MB_YESNOCANCEL);
            if(lang==IDCANCEL)return 0;
            ru=lang==IDYES;
            int look=MessageBoxW(w,T(L"Да — стекло, нет — минимализм. Отмена оставит текущую тему.",L"Yes for glass, No for minimal. Cancel keeps your theme.").c_str(),L"Desktop Folders   ·   2 / 4",MB_YESNOCANCEL);
            if(look!=IDCANCEL)opt[0]=look==IDYES?5:3;
            Changed();
            MessageBoxW(w,T(L"Правый клик по папке → Открыть виджет. В меню трея доступны фильтры, профили и темы.",L"Right-click a folder to open a widget. Use the tray menu for filters, profiles and themes.").c_str(),L"Desktop Folders   ·   3 / 4",MB_OK);
            if (UiBox(mainWnd, T(L"Добро пожаловать в Desktop Folders!\n\nПеретащите ярлыки и файлы на папку, чтобы собрать их вместе. Нажмите на папку, чтобы открыть её. Правый клик открывает меню действий.\n\nПоказать список жестов и горячих клавиш?", L"Welcome to Desktop Folders!\n\nDrop shortcuts and files onto a folder to collect them. Click a folder to open it. Right-click opens the actions menu.\n\nShow the list of gestures and shortcuts?").c_str(), L"Desktop Folders", MB_YESNO) == IDYES) HelpWindow();
            return 0;
        }
        if (msg == WM_TIMER && wp == 40) {
            KillTimer(w, 40); iconsPending = false; iconDeadline = GetTickCount64() + 50;
            for (int k = 0; k < (int)tiles.size(); ++k) if (tiles[k]) TilePaint(k);
            iconDeadline = 0; if (iconsPending) SetTimer(w, 40, 15, 0); return 0;
        }
        if (msg == WM_TIMER && wp == 9) { CheckFull(); if (fullscr) SetTimer(w, 9, 2000, 0); else KillTimer(w, 9); return 0; }
        if (msg == taskbarMsg) {
            APPBARDATA ab{sizeof ab, w, WM_APP + 3}; SHAppBarMessage(ABM_NEW, &ab);  // only for fullscreen notifications
            Tray(); Rebuild(); return 0;
        }
        if (msg == WM_DESTROY) { Actions::present(false); Boards::closeAll(); if (desktopMouseHook) { UnhookWindowsHookEx(desktopMouseHook); desktopMouseHook = nullptr; } APPBARDATA ab{sizeof ab, w}; SHAppBarMessage(ABM_REMOVE, &ab); NOTIFYICONDATAW n{sizeof n, w, 1}; Shell_NotifyIconW(NIM_DELETE, &n); PostQuitMessage(0); }
    }
    else if (!wcscmp(cls, L"DFSet") && msg == WM_COMMAND) { SettingsCommand(LOWORD(wp)); return 0; }
    else if (w == setWnd && msg == WM_DESTROY) setWnd = 0;
    if (msg == WM_DROPFILES && i >= 0) {
        HDROP d = (HDROP)wp; wchar_t f[MAX_PATH];
        for (UINT k = 0, n = DragQueryFileW(d, -1, 0, 0); k < n; k++) if (DragQueryFileW(d, k, f, MAX_PATH)) AddPath(i, f,true);
        DragFinish(d); Refresh(); return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static const ULONGLONG gStartTick = GetTickCount64();
int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int) {
    if (wcsstr(GetCommandLineW(), L"--release-all")) {  // used by the uninstaller: shows every hidden desktop original again
        CoInitialize(0); wchar_t appdata[MAX_PATH]; SHGetFolderPathW(0, CSIDL_APPDATA, 0, 0, appdata); std::wstring dir = DataRoot();
        HANDLE guard=CreateMutexW(nullptr,TRUE,L"DesktopFolders.Single");
        if(!guard||GetLastError()==ERROR_ALREADY_EXISTS)return 2;
        bool ok=true; for (int n = 0; n < 6; n++) { cfg = ConfigFile(dir, n); if (LoadFile(cfg)||LoadFile(cfg+L".bak")) { for (auto& f : folders) for (auto& it : f.items) if(!Release(it))ok=false; Save(); }
            else if(GetFileAttributesW(cfg.c_str())!=INVALID_FILE_ATTRIBUTES)ok=false;
            if(!RecoverLog(cfg,false))ok=false;
        }
        return ok?0:2;
    }
    HANDLE mtx = CreateMutexW(0, TRUE, L"DesktopFolders.Single");
    if (GetLastError() == ERROR_ALREADY_EXISTS && wcsstr(GetCommandLineW(), L"--restart")) for (int k = 0; k < 50 && GetLastError() == ERROR_ALREADY_EXISTS; k++) { CloseHandle(mtx); Sleep(100); mtx = CreateMutexW(0, TRUE, L"DesktopFolders.Single"); }
    if (GetLastError() == ERROR_ALREADY_EXISTS) { PostMessageW(FindWindowW(L"DFMain", 0), WM_APP + 2, 0, 0); return 0; }
    if (auto setCtx = (BOOL(WINAPI*)(HANDLE))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext")) setCtx((HANDLE)-4); else SetProcessDPIAware(); CoInitialize(0); ULONG_PTR tok; GdiplusStartupInput in; GdiplusStartup(&tok, &in, 0);
    HDC dc = GetDC(0); dpi = GetDeviceCaps(dc, LOGPIXELSX) / 96.f; ReleaseDC(0, dc);
    wchar_t app[MAX_PATH]; SHGetFolderPathW(0, CSIDL_APPDATA, 0, 0, app);
    std::wstring dir = DataRoot(); CreateDirectoryW(dir.c_str(), 0); DWORD pv = 0, len = sizeof pv; RegGetValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", L"Profile", RRF_RT_REG_DWORD, 0, &pv, &len);
    if(portable)pv=GetPrivateProfileIntW(L"App",L"Profile",0,(dir+L"\\local.ini").c_str());
    profile = pv < 6 ? pv : 0; cfg = ConfigFile(dir, profile);
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* e) -> LONG {
        Log(L"Crash, code " + std::to_wstring(e->ExceptionRecord->ExceptionCode));
        DWORD last = 0, len = sizeof last, now = (DWORD)_time64(0); RegGetValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", L"LastCrash", RRF_RT_REG_DWORD, 0, &last, &len);
        if (!portable && now - last > 120) { RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", L"LastCrash", REG_DWORD, &now, sizeof now); wchar_t exe[MAX_PATH]; GetModuleFileNameW(0, exe, MAX_PATH); ShellExecuteW(0, 0, exe, L"--restart", 0, SW_SHOWNORMAL); }
        return EXCEPTION_EXECUTE_HANDLER; });
    ru = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN;
    if (!LoadFile(cfg) && !LoadFile(cfg + L".bak")) {
        if (GetFileAttributesW(cfg.c_str()) != INVALID_FILE_ATTRIBUTES) Log(L"Config is damaged, a copy was kept"), CopyFileW(cfg.c_str(), (cfg + L".broken").c_str(), FALSE);
        folders = {{S(160), S(60), T(L"Игры", L"Games"), {}}};
    }
    if(!wcsstr(GetCommandLineW(),L"--safe")&&GetFileAttributesW(cfg.c_str())!=INVALID_FILE_ATTRIBUTES){
        auto snapshot=cfg+L".before-1.0.0";
        if(CopyFileW(cfg.c_str(),snapshot.c_str(),TRUE)){
            CopyFileW((cfg+L".views.ini").c_str(),(snapshot+L".views.ini").c_str(),TRUE);
            Save();
        }
    }
    if(wcsstr(GetCommandLineW(),L"--safe")){std::fill(opt+24,opt+35,0);opt[0]=3;opt[3]=0;opt[13]=1;opt[20]=1;for(auto& g:folders)g.theme=-1;}
    WNDCLASSW c{}; c.lpfnWndProc = Proc; c.hInstance = h; c.hIcon = LoadIconW(h, MAKEINTRESOURCEW(1));
    if (auto mode = (int(WINAPI*)(int))(void*)GetProcAddress(LoadLibraryW(L"uxtheme.dll"), MAKEINTRESOURCEA(135))) mode(2); c.hCursor = LoadCursorW(0, IDC_ARROW);
    for (auto n : {L"DFMain", L"DFTile", L"DFPanel"}) { c.lpszClassName = n; RegisterClassW(&c); }
    INITCOMMONCONTROLSEX ic{sizeof ic, ICC_HOTKEY_CLASS|ICC_LISTVIEW_CLASSES}; InitCommonControlsEx(&ic);
    c.lpszClassName = L"DFSet"; c.hbrBackground = Back(); RegisterClassW(&c);
    c.lpszClassName = L"DFAsk"; c.hbrBackground = Back(); RegisterClassW(&c);
    WNDCLASSW mc{}; mc.lpfnWndProc = MarqueeWndProc; mc.hInstance = h; mc.hCursor = LoadCursorW(nullptr, IDC_ARROW); mc.lpszClassName = L"DFMarquee"; RegisterClassW(&mc);
    {   // one backup per day, kept for two weeks
        std::wstring bdir = cfg.substr(0, cfg.find_last_of(L'\\')) + L"\\backups"; CreateDirectoryW(bdir.c_str(), 0); SYSTEMTIME t; GetLocalTime(&t); wchar_t nm[48];
        swprintf(nm, 48, L"\\config%d-%04d%02d%02d.txt", profile + 1, t.wYear, t.wMonth, t.wDay); CopyFileW(cfg.c_str(), (bdir + nm).c_str(), TRUE);
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((bdir + L"\\config*.txt").c_str(), &fd); FILETIME nowFt; GetSystemTimeAsFileTime(&nowFt);
        if (h != INVALID_HANDLE_VALUE) { do { ULARGE_INTEGER a, b; a.LowPart = fd.ftLastWriteTime.dwLowDateTime; a.HighPart = fd.ftLastWriteTime.dwHighDateTime; b.LowPart = nowFt.dwLowDateTime; b.HighPart = nowFt.dwHighDateTime;
            if (b.QuadPart > a.QuadPart && b.QuadPart - a.QuadPart > 14ull * 864000000000ull) DeleteFileW((bdir + L"\\" + fd.cFileName).c_str()); } while (FindNextFileW(h, &fd)); FindClose(h); }
    }
    taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");
    mainWnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"DFMain", L"Desktop Folders", WS_POPUP, 0, 0, 0, 0, 0, 0, h, 0);
    panel = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_ACCEPTFILES, L"DFPanel", L"", WS_POPUP, 0, 0, 0, 0, 0, 0, h, 0); slots[0].panel = panel;
    lastSignature = MonitorSignature(); if(!wcsstr(GetCommandLineW(),L"--safe"))Boards::restore(); SendMessageW(mainWnd, taskbarMsg, 0, 0);
    if (!portable && !wcsstr(GetCommandLineW(),L"--safe") && RegGetValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", L"FirstRun", RRF_RT_REG_DWORD, 0, 0, 0)) { DWORD one = 1; RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", L"FirstRun", REG_DWORD, &one, sizeof one); SetTimer(mainWnd, 50, 900, 0); }
    if(Actions::setting(L"RestoreIcons")==L"1"){
        if(HWND v=DesktopListView()){ShowWindowAsync(v,SW_SHOWNOACTIVATE);Actions::put(L"RestoreIcons",L"0");}
    }
    if(!Actions::safe()){if(GetFileAttributesW(cfg.c_str())==INVALID_FILE_ATTRIBUTES)Save();StartHistory();}
    if(!RegisterHotKey(mainWnd,4,MOD_NOREPEAT|MOD_CONTROL|MOD_ALT,'P'))Log(L"Ctrl+Alt+P unavailable");
    SetTimer(mainWnd,62,1000,0);
    if (!portable && !opt[20]) SetTimer(mainWnd, 51, 6000, 0);
    desktopMouseHook = SetWindowsHookExW(WH_MOUSE_LL, DesktopMouseProc, h, 0);
    if (!desktopMouseHook) Log(L"Could not install desktop selection mouse hook");
    SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, 0, [](HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { PostMessageW(mainWnd, WM_APP + 5, 0, 0); }, 0, 0, WINEVENT_OUTOFCONTEXT);
    PIDLIST_ABSOLUTE deskId = 0; SHGetSpecialFolderLocation(0, CSIDL_DESKTOPDIRECTORY, &deskId);
    SHChangeNotifyEntry ne{deskId, FALSE}; SHChangeNotifyRegister(mainWnd, SHCNRF_ShellLevel | SHCNRF_NewDelivery, SHCNE_CREATE, WM_APP + 4, 1, &ne); Hotkeys(false);
    Log(L"Started " + std::to_wstring(gStartTick / 1000) + L" s after Windows boot; own start-up took " + std::to_wstring(GetTickCount64() - gStartTick) + L" ms");
    MSG m; while (GetMessageW(&m, 0, 0, 0) > 0) { if(m.message==WM_TIMER&&m.hwnd==mainWnd&&m.wParam==62)Actions::update();
        if(m.message==WM_KEYDOWN&&editGroup<0&&open_>=0&&(GetKeyState(VK_CONTROL)&0x8000)&&(m.wParam=='Z'||m.wParam=='Y')&&m.hwnd==panel){Actions::run(m.wParam=='Z'?239:246);continue;}
        if(m.message==WM_KEYDOWN&&m.wParam==VK_RETURN&&GetParent(m.hwnd)&&std::any_of(Boards::live.begin(),Boards::live.end(),[&](auto b){return b->edit==m.hwnd;})){SendMessageW(GetParent(m.hwnd),WM_COMMAND,IDOK,0);continue;} if (setWnd && IsDialogMessageW(setWnd, &m)) continue; TranslateMessage(&m); DispatchMessageW(&m); }
    TrimIcons(0);GdiFlush(); GdiplusShutdown(tok); return 0;
}
