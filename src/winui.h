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
    { int id = GetDlgCtrlID(d->hwndItem); if (id >= 200 && id < 205 && id - 200 == navPage) { SolidBrush sel(Color(64, 96, 205, 255)); g.FillPath(&sel, &p); SolidBrush bar(accent); g.FillRectangle(&bar, RectF((float)S(2), H * .25f, (float)S(3), H * .5f)); } }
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
static int DropList(RECT a, const std::vector<std::wstring>& items, int sel) {
    static bool reg = false; if (!reg) { WNDCLASSW c{}; c.lpfnWndProc = DefWindowProcW; c.hInstance = GetModuleHandleW(0); c.lpszClassName = L"DFDrop"; RegisterClassW(&c); reg = true; }
    const int n = (int)items.size(), ih = S(34), pad = S(6), w = max<int>(a.right - a.left, S(160)), h = ih * n + pad * 2; int x = a.left, y = a.bottom + S(4);
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); if (y + h > wa.bottom) y = a.top - h - S(4); if (x + w > wa.right) x = wa.right - w;
    HWND d = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DFDrop", L"", WS_POPUP, x, y, w, h, 0, 0, GetModuleHandleW(0), 0);
    DWORD rc = 2; DwmSetWindowAttribute(d, 33, &rc, sizeof rc);
    int hot = sel, result = -2;
    auto paint = [&] {
        Bitmap bm(w, h, PixelFormat32bppARGB);
        { Graphics g(&bm); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.Clear(Color(255, 38, 38, 42));
          Pen bp(Color(255, 74, 74, 82), 1.f); g.DrawRectangle(&bp, 0, 0, w - 1, h - 1);
          FontFamily ff(L"Segoe UI"); Font ft(&ff, (float)S(13), FontStyleRegular, UnitPixel); StringFormat sf; sf.SetLineAlignment(StringAlignmentCenter); sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
          for (int k = 0; k < n; k++) {
              RectF ir((float)pad, (float)(pad + k * ih), (float)(w - 2 * pad), (float)ih);
              if (k == hot) { GraphicsPath gp; Round(gp, RectF(ir.X + 2, ir.Y + 1, ir.Width - 4, ir.Height - 2), (float)S(12)); SolidBrush hb(Color(255, 64, 64, 72)); g.FillPath(&hb, &gp); }
              if (k == sel) { SolidBrush ac(Color(255, 96, 205, 255)); g.FillRectangle(&ac, RectF(ir.X + S(6), ir.Y + ih * .3f, (float)S(3), ih * .4f)); }
              SolidBrush tb(k == sel ? Color(255, 120, 215, 255) : Color(255, 240, 240, 244)); g.DrawString(items[k].c_str(), -1, &ft, RectF(ir.X + S(18), ir.Y, ir.Width - S(26), ir.Height), &sf, &tb);
          } }
        HDC dc = GetDC(d); Graphics gw(dc); gw.DrawImage(&bm, 0, 0); ReleaseDC(d, dc);
    };
    ShowWindow(d, SW_SHOWNA); SetCapture(d); paint();
    MSG m;
    while (result == -2 && GetMessageW(&m, 0, 0, 0) > 0) {
        if (m.message == WM_MOUSEMOVE || m.message == WM_LBUTTONDOWN || m.message == WM_LBUTTONUP) {
            POINT p{GET_X_LPARAM(m.lParam), GET_Y_LPARAM(m.lParam)}; RECT cr; GetClientRect(d, &cr); bool inside = PtInRect(&cr, p);
            int idx = inside ? (p.y - pad) / ih : -1; if (idx < 0 || idx >= n) idx = -1;
            if (m.message == WM_MOUSEMOVE) { if (idx != hot) { hot = idx; paint(); } } else if (m.message == WM_LBUTTONDOWN) result = idx >= 0 ? idx : -1;
            continue;
        }
        if (m.message == WM_KEYDOWN) {
            if (m.wParam == VK_ESCAPE) result = -1; else if (m.wParam == VK_RETURN) result = hot < 0 ? -1 : hot;
            else if (m.wParam == VK_DOWN) { hot = (hot + 1) % n; paint(); } else if (m.wParam == VK_UP) { hot = (hot + n - 1) % n; paint(); }
            continue;
        }
        TranslateMessage(&m); DispatchMessageW(&m);
    }
    ReleaseCapture(); DestroyWindow(d); return result < 0 ? -1 : result;
}
static void UiClick(HWND c) {
    auto it = ui.find(c); if (it == ui.end()) return; Ui& u = it->second;
    if (u.kind == 1) u.val = !u.val;
    if (u.kind == 3) { u.capture = true; SetFocus(c); }
    if (u.kind == 2) { RECT r; GetWindowRect(c, &r); int n = DropList(r, u.items, u.sel); if (n >= 0) u.sel = n; }
    InvalidateRect(c, 0, FALSE);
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
