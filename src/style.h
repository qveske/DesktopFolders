// Dark owner-drawn menus and dark dialogs
#pragma once
static std::vector<std::pair<std::wstring, bool>> mtext;  // text, has submenu
static HBRUSH Back() { static HBRUSH b = CreateSolidBrush(RGB(32, 32, 32)); return b; }
static void Own(HMENU m) {
    for (int i = 0; i < GetMenuItemCount(m); i++) {
        wchar_t b[260] = L""; MENUITEMINFOW mi{sizeof mi}; mi.fMask = MIIM_STRING | MIIM_FTYPE | MIIM_SUBMENU; mi.dwTypeData = b; mi.cch = 260;
        GetMenuItemInfoW(m, i, TRUE, &mi); HMENU sub = mi.hSubMenu;
        mtext.push_back({mi.fType & MFT_SEPARATOR ? L"" : b, sub != 0});
        mi.fMask = MIIM_FTYPE | MIIM_DATA; mi.fType |= MFT_OWNERDRAW; mi.dwItemData = mtext.size() - 1; SetMenuItemInfoW(m, i, TRUE, &mi);
        if (sub) Own(sub);
    }
}
static int menuMinW = 0;  // dropdown lists are at least as wide as their control
static int Popup(HMENU m, POINT p, HWND owner) {
    mtext.clear(); Own(m);
    MENUINFO in{sizeof in}; in.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS; in.hbrBack = Back(); SetMenuInfo(m, &in);
    SetForegroundWindow(owner);
    return TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, owner, 0);
}
static void MeasureItem(MEASUREITEMSTRUCT* m) {
    const std::wstring& t = mtext[m->itemData].first;
    HDC dc = GetDC(0); HGDIOBJ o = SelectObject(dc, UiFont()); SIZE z{}; GetTextExtentPoint32W(dc, t.c_str(), t.size(), &z); SelectObject(dc, o); ReleaseDC(0, dc);
    m->itemWidth = max((UINT)(z.cx + S(56)), (UINT)max(0, menuMinW - S(10))); m->itemHeight = t.empty() ? S(9) : S(30);
}
static void DrawItem(DRAWITEMSTRUCT* d) {
    auto& it = mtext[d->itemData]; RECT r = d->rcItem; HDC dc = d->hDC;
    DWORD round = 2; DwmSetWindowAttribute(WindowFromDC(dc), 33, &round, sizeof round);
    FillRect(dc, &r, Back()); SetBkMode(dc, TRANSPARENT); HGDIOBJ of = SelectObject(dc, UiFont());
    if (it.first.empty()) { RECT l{r.left + S(10), (r.top + r.bottom) / 2, r.right - S(10), (r.top + r.bottom) / 2 + 1}; SetBkColor(dc, RGB(70, 72, 100)); ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &l, L"", 0, 0); }
    else {
        if (d->itemState & ODS_SELECTED) {
            HBRUSH b = CreateSolidBrush(RGB(62, 62, 62)); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(NULL_PEN));
            RoundRect(dc, r.left + S(4), r.top + 1, r.right - S(4), r.bottom, S(10), S(10)); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b);
        }
        SetTextColor(dc, RGB(240, 240, 250)); RECT t{r.left + S(28), r.top, r.right - S(8), r.bottom};
        DrawTextW(dc, it.first.c_str(), -1, &t, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        if (it.second) DrawTextW(dc, L"›", -1, &t, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
        if (d->itemState & ODS_CHECKED) { SetTextColor(dc, RGB(96, 205, 255)); RECT c{r.left + S(10), r.top, t.left, r.bottom}; DrawTextW(dc, L"✓", -1, &c, DT_SINGLELINE | DT_VCENTER); }
    }
    SelectObject(dc, of); ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);  // hides the system arrow
}
