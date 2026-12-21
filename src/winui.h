// WinUI-like controls: every button, toggle, list, hotkey box and dialog is drawn here
#pragma once
struct Ui { int kind = 0, sel = 0, val = 0; bool capture = false, hot = false; std::vector<std::wstring> items; };  // 0 button, 1 toggle, 2 list, 3 hotkey, 4 accent, 5 wheel
static std::map<HWND, Ui> ui; static int navPage = 0;
static void Round(GraphicsPath& p, RectF r, float d);
static std::wstring HotName(int v) {
    if (!v) return L"—";
    int f = HIBYTE(v); wchar_t k[32] = L""; GetKeyNameTextW(MapVirtualKeyW(LOBYTE(v), 0) << 16, k, 32);
    return std::wstring(f & HOTKEYF_CONTROL ? L"Ctrl + " : L"") + (f & HOTKEYF_ALT ? L"Alt + " : L"") + (f & HOTKEYF_SHIFT ? L"Shift + " : L"") + k;
}
static void WheelPick(HWND w, int x, int y) {
    RECT r; GetClientRect(w, &r); float R = r.right / 2.f, dx = x - R, dy = y - R, s = min(1.f, sqrtf(dx * dx + dy * dy) / R), h = (atan2f(dy, dx) + 3.14159265f) * 3 / 3.14159265f;
    auto ch = [&](float n) { float k = fmodf(n + h, 6.f); return int(255 * (1 - s * max(0.f, min(1.f, min(k, 4 - k))))); };
    wchar_t b[16]; swprintf(b, 16, L"#%02X%02X%02X", ch(5), ch(3), ch(1)); SetDlgItemTextW(GetParent(w), 1001, b);
}
static void UiDraw(DRAWITEMSTRUCT* d) {
    Ui& u = ui[d->hwndItem]; RECT r = d->rcItem; int W = r.right, H = r.bottom; HDC dc = d->hDC;
    FillRect(dc, &r, Back());
    if (u.kind == 5) {
        std::vector<DWORD> px(W * H, 0x202020);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            float R = W / 2.f, dx = x - R, dy = y - R, s = sqrtf(dx * dx + dy * dy) / R; if (s > 1) continue;
            float h = (atan2f(dy, dx) + 3.14159265f) * 3 / 3.14159265f;
            auto ch = [&](float n) { float k = fmodf(n + h, 6.f); return DWORD(255 * (1 - s * max(0.f, min(1.f, min(k, 4 - k))))); };
            px[y * W + x] = ch(5) << 16 | ch(3) << 8 | ch(1);
        }
        BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB};
        SetDIBitsToDevice(dc, 0, 0, W, H, 0, 0, 0, H, px.data(), &bi, DIB_RGB_COLORS); return;
    }
    Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
    bool down = d->itemState & ODS_SELECTED; Color accent(96, 205, 255);
    wchar_t t[128] = L""; GetWindowTextW(d->hwndItem, t, 128); std::wstring s = t; SetBkMode(dc, TRANSPARENT); SelectObject(dc, UiFont());
    if (u.kind == 1) {
        GraphicsPath p; Round(p, RectF(.5f, H / 2.f - S(10), S(40) - 1.f, S(20)), S(20));
        SolidBrush fill(u.val ? (u.hot ? Color(130, 218, 255) : accent) : Color(u.hot ? 62 : 45, u.hot ? 62 : 45, u.hot ? 66 : 45)), knob(u.val ? Color(0, 0, 0) : Color(u.hot ? 235 : 200, u.hot ? 235 : 200, u.hot ? 235 : 200)); Pen edge(u.val || u.hot ? accent : Color(150, 150, 150), u.hot ? 1.8f : 1.f);
        g.FillPath(&fill, &p); g.DrawPath(&edge, &p); g.FillEllipse(&knob, RectF(u.val ? S(24) : S(4), H / 2.f - S(6), S(12), S(12))); return;
    }
    GraphicsPath p; Round(p, RectF(.5f, .5f, W - 1.f, H - 1.f), S(8));
    SolidBrush fill(u.kind == 4 ? (u.hot ? Color(130, 218, 255) : accent) : down ? Color(36, 36, 38) : u.hot ? Color(68, 68, 74) : Color(48, 48, 48)); Pen edge(u.capture || (u.hot && u.kind != 4) ? accent : Color(66, 66, 66), u.hot ? 1.5f : 1.f);
    g.FillPath(&fill, &p); g.DrawPath(&edge, &p);
    { int id = GetDlgCtrlID(d->hwndItem); if (id >= 200 && id < 206 && id - 200 == navPage) { SolidBrush sel(Color(64, 96, 205, 255)); g.FillPath(&sel, &p); SolidBrush bar(accent); g.FillRectangle(&bar, RectF((float)S(2), H * .25f, (float)S(3), H * .5f)); } }
    if (u.kind == 2 && u.sel >= 0 && u.sel < (int)u.items.size()) s = u.items[u.sel];
    if (u.kind == 3) s = u.capture ? L"…" : HotName(u.val);
    SetTextColor(dc, u.kind == 4 ? RGB(0, 0, 0) : RGB(245, 245, 245)); RECT q{S(10), 0, W - S(10), H};
    DrawTextW(dc, s.c_str(), -1, &q, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | (u.kind == 2 ? DT_LEFT : DT_CENTER));
    if (u.kind == 2) DrawTextW(dc, L"⌄", -1, &q, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
}
static LRESULT CALLBACK UiProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    Ui& u = ui[w]; auto redraw = [&] { InvalidateRect(w, 0, FALSE); };
    switch (msg) {
    case CB_ADDSTRING: u.items.push_back((const wchar_t*)lp); return u.items.size() - 1;
    case CB_SETCURSEL: u.sel = (int)wp; redraw(); return wp;
    case CB_GETCURSEL: return u.sel;
    case BM_SETCHECK: case HKM_SETHOTKEY: u.val = (int)wp; redraw(); return 0;
    case BM_GETCHECK: case HKM_GETHOTKEY: return u.val;
    case WM_GETDLGCODE: if (u.capture) return DLGC_WANTALLKEYS; break;
    case WM_KILLFOCUS: u.capture = false; break;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (u.capture) {
            if (wp == VK_CONTROL || wp == VK_SHIFT || wp == VK_MENU) return 0;
            if (wp == VK_BACK || wp == VK_DELETE) u.val = 0;
            else if (wp != VK_ESCAPE) u.val = MAKEWORD(wp, (GetKeyState(VK_CONTROL) < 0 ? HOTKEYF_CONTROL : 0) | (GetKeyState(VK_MENU) < 0 ? HOTKEYF_ALT : 0) | (GetKeyState(VK_SHIFT) < 0 ? HOTKEYF_SHIFT : 0));
            u.capture = false; redraw(); return 0;
        }
        break;
    case WM_MOUSELEAVE: u.hot = false; redraw(); break;
    case WM_SETCURSOR: if (u.kind != 5) { SetCursor(LoadCursorW(0, IDC_HAND)); return TRUE; } break;
    case WM_LBUTTONDOWN: case WM_MOUSEMOVE:
        if (msg == WM_MOUSEMOVE && !u.hot && u.kind != 5) { u.hot = true; TRACKMOUSEEVENT te{sizeof te, TME_LEAVE, w, 0}; TrackMouseEvent(&te); redraw(); }
        if (u.kind == 5 && (wp & MK_LBUTTON)) WheelPick(w, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        break;
    case WM_NCDESTROY: ui.erase(w); break;
    }
    return DefSubclassProc(w, msg, wp, lp);
}
static HWND UiMake(HWND parent, int kind, const std::wstring& text, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, L"BUTTON", text.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, x, y, w, h, parent, (HMENU)(INT_PTR)id, 0, 0);
    ui[c].kind = kind; SetWindowSubclass(c, UiProc, 2, 0); SendMessageW(c, WM_SETFONT, (WPARAM)UiFont(), 1); return c;
}
static HWND activeDropOwner=nullptr;
static int DropList(HWND control,const std::vector<std::wstring>& items,int sel){
    HWND owner=GetAncestor(control,GA_ROOT);
    if(activeDropOwner||items.empty()||!owner||IsIconic(owner))return -1;
    HMENU menu=CreatePopupMenu();if(!menu)return -1;
    for(int i=0;i<int(items.size());++i)
        AppendMenuW(menu,MF_STRING|(i==sel?MF_CHECKED:0),i+1,items[i].c_str());
    RECT r{};GetWindowRect(control,&r);
    TPMPARAMS bounds{sizeof bounds,r};
    mtext.clear();Own(menu);
    MENUINFO info{sizeof info};info.fMask=MIM_BACKGROUND;info.hbrBack=Back();SetMenuInfo(menu,&info);
    activeDropOwner=owner;
    int id=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_VERTICAL|TPM_LEFTALIGN,
                            r.left,r.bottom,owner,&bounds);
    activeDropOwner=nullptr;
    DestroyMenu(menu);return id-1;
}
static void UiClick(HWND c) {
    auto it=ui.find(c);if(it==ui.end())return;
    if(it->second.kind==1)it->second.val=!it->second.val;
    if(it->second.kind==3){it->second.capture=true;SetFocus(c);}
    if(it->second.kind==2){
        int n=DropList(c,it->second.items,it->second.sel);
        auto current=ui.find(c);
        if(current==ui.end())return;
        if(n>=0&&n<int(current->second.items.size()))current->second.sel=n;
    }
    if(IsWindow(c))InvalidateRect(c,nullptr,FALSE);
}
static HWND Dialog(const std::wstring& title, int w, int h) {
    HWND d = CreateWindowExW(WS_EX_TOPMOST, L"DFAsk", title.c_str(), WS_CAPTION | WS_SYSMENU, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, 0, 0, 0, 0);
    DarkTitle(d); return d;
}
static int Modal(HWND d) {
    ShowWindow(d, SW_SHOW); SetForegroundWindow(d); MSG m; int res = 0; while (PeekMessageW(&m, 0, WM_APP + 1, WM_APP + 1, PM_REMOVE)) {}
    while (!res && GetMessageW(&m, 0, 0, 0) > 0) { if (m.message == WM_APP + 1) res = (int)m.wParam; else if (!IsDialogMessageW(d, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    return res;
}
static int UiBox(HWND, const wchar_t* text, const wchar_t* title, UINT flags) {
    HWND d = Dialog(title, S(420), S(190));
    HWND st = CreateWindowW(L"STATIC", text, WS_CHILD | WS_VISIBLE, S(20), S(18), S(364), S(80), d, 0, 0, 0); SendMessageW(st, WM_SETFONT, (WPARAM)UiFont(), 1);
    bool yn = (flags & 0xF) == MB_YESNO;
    UiMake(d, 4, yn ? (ru ? L"Да" : L"Yes") : L"OK", S(yn ? 160 : 274), S(108), S(110), S(32), yn ? IDYES : IDOK);
    if (yn) UiMake(d, 0, ru ? L"Нет" : L"No", S(280), S(108), S(110), S(32), IDNO);
    int r = Modal(d); DestroyWindow(d); return r;
}
static bool ColorDialog(COLORREF& color) {
    HWND d = Dialog(T(L"Цвет", L"Colour"), S(280), S(360));
    UiMake(d, 5, L"", S(32), S(14), S(200), S(200), 1000);
    wchar_t b[16]; swprintf(b, 16, L"#%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
    HWND e = CreateWindowW(L"EDIT", b, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_CENTER, S(32), S(228), S(200), S(28), d, (HMENU)1001, 0, 0); SendMessageW(e, WM_SETFONT, (WPARAM)UiFont(), 1);
    UiMake(d, 4, L"OK", S(32), S(272), S(95), S(32), IDOK); UiMake(d, 0, T(L"Отмена", L"Cancel"), S(137), S(272), S(95), S(32), IDCANCEL);
    int res;
    do res = Modal(d); while (res == 1000);
    GetWindowTextW(e, b, 16); DestroyWindow(d);
    unsigned v; if (res != IDOK || swscanf(b[0] == L'#' ? b + 1 : b, L"%6x", &v) != 1) return false;
    color = RGB(v >> 16 & 255, v >> 8 & 255, v & 255); return true;
}
