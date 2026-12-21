// Settings window and global hotkeys
#pragma once
static HWND setWnd;
static void Hotkeys(bool warn) {
    UnregisterHotKey(mainWnd,3);
    if(!RegisterHotKey(mainWnd,3,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'K'))Log(L"Ctrl+Alt+K unavailable");
    for (int k = 0; k < 2; k++) {
        UnregisterHotKey(mainWnd, k); int v = opt[5 + k], f = HIBYTE(v);
        UINT mod = MOD_NOREPEAT | (f & HOTKEYF_ALT ? MOD_ALT : 0) | (f & HOTKEYF_CONTROL ? MOD_CONTROL : 0) | (f & HOTKEYF_SHIFT ? MOD_SHIFT : 0);
        if (v && !RegisterHotKey(mainWnd, k, mod, LOBYTE(v)) && warn)
            Log(L"Hotkey is taken"), UiBox(0, T(L"Это сочетание клавиш уже занято.", L"This hotkey is already taken.").c_str(), L"Desktop Folders", MB_ICONWARNING);
    }
}
static bool AutoRun() { if(portable)return false; return !RegGetValueW(HKEY_CURRENT_USER, RUN, L"DesktopFolders", RRF_RT_REG_SZ, 0, 0, 0); }
static void SetAutoRun(bool on) { if(portable)return;
    HKEY k; if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN, 0, KEY_SET_VALUE, &k)) return;
    wchar_t e[MAX_PATH + 3] = L"\""; GetModuleFileNameW(0, e + 1, MAX_PATH); wcscat(e, L"\"");
    if (on) RegSetValueExW(k, L"DesktopFolders", 0, REG_SZ, (BYTE*)e, (wcslen(e) + 1) * 2); else RegDeleteValueW(k, L"DesktopFolders");
    RegCloseKey(k);
}
static float sk = 1; static int sec = -1;
static int Z(int v) { return int(S(v) * sk); }
static HWND Ctl(const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c;
    if (!wcscmp(cls, L"STATIC")) { c = CreateWindowExW(0, cls, text.c_str(), WS_CHILD | WS_VISIBLE, Z(x), Z(y), Z(w), Z(h), setWnd, 0, 0, 0); SendMessageW(c, WM_SETFONT, (WPARAM)UiFont(), 1); }
    else {
        int kind = !wcscmp(cls, L"COMBOBOX") ? 2 : !wcscmp(cls, L"BUTTON") ? (id == IDOK ? 4 : (style & 0xF) == BS_AUTOCHECKBOX ? 1 : 0) : 3;
        c = UiMake(setWnd, kind, text, Z(x), Z(y), Z(kind == 1 ? 42 : w), Z(kind == 2 ? 30 : h), id);
    }
    SetWindowLongPtrW(c, GWLP_USERDATA, sec); return c;
}
static void Combo(const std::wstring& label, int id, int y, std::vector<std::wstring> v, int sel, int dx = 0) {
    Ctl(L"STATIC", label, 0, 16 + dx, y + 4, 160, 20, 0);
    HWND c = Ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST, 180 + dx, y, 190, 200, id);
    for (auto& s : v) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)s.c_str());
    SendMessageW(c, CB_SETCURSEL, sel, 0);
}
static HWND Check(const std::wstring& label, int y, int id, int dx = 0) {
    Ctl(L"STATIC", label, 0, 66 + dx, y + 3, 300, 20, 0); return Ctl(L"BUTTON", L"", BS_AUTOCHECKBOX, 16 + dx, y, 18, 22, id);
}
static std::vector<std::wstring> Themes() {
    return {T(L"Стандартная", L"Standard"), L"Acrylic", T(L"Тёмная", L"Dark"), T(L"Минимал", L"Minimal"), T(L"Пиксельная", L"Pixel"), L"Liquid Glass", L"Pure Glass", L"Windows XP Luna", L"Windows 7 Aero", L"macOS Modern"};
}
static void ShowPage(int n) {
    navPage = n; for (int k = 200; k < 206; k++) if (HWND b = GetDlgItem(setWnd, k)) InvalidateRect(b, 0, FALSE);
    for (HWND c = GetWindow(setWnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) { int p = (int)GetWindowLongPtrW(c, GWLP_USERDATA); ShowWindow(c, p < 0 || p == n ? SW_SHOW : SW_HIDE); }
}
static const int LOOK[] = {0, 2, 3, 9, 10, 11, 12, 16, 17};  // options stored in an appearance preset
static void Preset(int slot, bool save) {
    int v[9]; for (int k = 0; k < 9; k++) v[k] = opt[LOOK[k]];
    if(portable){
        auto path=cfg+L".preset"+std::to_wstring(slot);FILE* file=_wfopen(path.c_str(),save?L"wb":L"rb");if(!file)return;
        if(save)fwrite(v,sizeof v,1,file);else if(fread(v,sizeof v,1,file)==1){
            const int lo[]={0,40,0,0,0,0,0,0,0},hi[]={9,100,1,4,4,4,16777215,1,1};
            for(int j=0;j<9;j++)if(v[j]>=lo[j]&&v[j]<=hi[j])opt[LOOK[j]]=v[j];
        }fclose(file);return;
    }
    std::wstring n = L"Preset" + std::to_wstring(slot); DWORD len = sizeof v;
    if (save) { RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", n.c_str(), REG_BINARY, v, len); return; }
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\DesktopFolders", n.c_str(), RRF_RT_REG_BINARY, 0, v, &len)) { MessageBeep(MB_ICONWARNING); return; }
    for (int k = 0; k < 9; k++) opt[LOOK[k]] = v[k];
}
static void ExtraAction(int,int);
static void Settings() {
    if (setWnd) DestroyWindow(setWnd);
    RECT wa{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); sk = min(1.f, (wa.bottom - wa.top) / float(S(500)));
    setWnd = CreateWindowExW(WS_EX_APPWINDOW, L"DFSet", T(L"Настройки", L"Settings").c_str(), WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        (wa.right - Z(640)) / 2, (wa.bottom - Z(470)) / 2, Z(640), Z(470), 0, 0, 0, 0);
    DarkTitle(setWnd);
    DWORD corner = 2; DwmSetWindowAttribute(setWnd, 33, &corner, sizeof corner);
    auto button = [](const std::wstring& t, int x, int y, int w, int id) { Ctl(L"BUTTON", t, 0, x, y, w, 30, id); };
    auto check = [](const std::wstring& t, int y, int id, int v) { SendMessageW(Check(t, y, id, 184), BM_SETCHECK, v, 0); };
    auto combo = [](const std::wstring& t, int id, int y, std::vector<std::wstring> v, int sel) { Combo(t, id, y, v, sel, 184); };
    sec = -1;
    const std::wstring pages[] = {T(L"Общие", L"General"), T(L"Внешний вид", L"Appearance"), T(L"Анимации", L"Animation"), T(L"Панель и док", L"Popup and dock"), T(L"Копии и о программе", L"Backup and about"), T(L"Инструменты",L"Tools")};
    for (int k = 0; k < 6; k++) button(pages[k], 12, 14 + k * 36, 172, 200 + k);
    button(T(L"Найти параметр…",L"Find setting…"),12,244,172,168);
    button(L"OK", 500, 390, 110, IDOK);
    sec = 0;
    combo(L"Язык / Language", 101, 14, {L"Русский", L"English"}, ru ? 0 : 1);
    check(T(L"Запускать с Windows", L"Start with Windows"), 56, 112, AutoRun()); if(portable)EnableWindow(GetDlgItem(setWnd,112),FALSE);
    check(T(L"Значок в трее", L"Tray icon"), 86, 140, opt[13]);
    check(T(L"Скрывать при полноэкранных играх", L"Hide during fullscreen apps"), 116, 141, opt[14]);
    check(T(L"Предлагать новые ярлыки", L"Suggest new shortcuts"), 146, 147, opt[19]);
    for (int k = 0; k < 2; k++) {
        Ctl(L"STATIC", k ? T(L"Скрыть/показать всё", L"Hide/show all") : T(L"Поиск", L"Search"), 0, 200, 188 + k * 34, 160, 22, 0);
        SendMessageW(Ctl(HOTKEY_CLASSW, L"", WS_BORDER, 364, 184 + k * 34, 190, 26, 120 + k), HKM_SETHOTKEY, opt[5 + k], 0);
    }
    button(T(L"Горячие клавиши и жесты", L"Shortcuts and gestures"), 200, 262, 350, 160);
    check(T(L"Двойной клик по фону скрывает папки",L"Double-click desktop to hide folders"),304,166,opt[21]);
    check(T(L"Скрывать после минуты простоя",L"Hide after one minute idle"),334,167,opt[22]);
    sec = 1;
    combo(T(L"Тема", L"Theme"), 102, 14, Themes(), opt[0]);
    combo(T(L"Непрозрачность", L"Opacity"), 104, 50, {L"100%", L"85%", L"70%", L"55%"}, (100 - opt[2]) / 15);
    check(T(L"Счётчик ярлыков", L"Item counter"), 90, 142, opt[15]);
    check(T(L"Проявлять папки при наведении", L"Reveal on hover"), 120, 145, opt[16]);
    check(T(L"Только значки", L"Icon only"), 150, 146, opt[17]);
    button(T(L"Цвет папок…", L"Folder colour…"), 200, 186, 160, 133); button(L"HEX…", 370, 186, 100, 134);
    button(T(L"Применить общий цвет ко всем", L"Apply global color to all"), 200, 222, 270, 135);
    combo(T(L"Пресет оформления", L"Look preset"), 109, 264, {L"1", L"2", L"3"}, 0);
    button(T(L"Сохранить пресет", L"Save preset"), 200, 300, 170, 150); button(T(L"Применить пресет", L"Apply preset"), 380, 300, 170, 151);
    combo(T(L"Скругление",L"Corners"),169,342,{T(L"По теме",L"Theme"),L"6 px",L"12 px",L"18 px",L"24 px"},opt[23]);
    button(T(L"Предпросмотр",L"Preview"),200,390,155,170);
    sec = 2;
    check(T(L"Анимации", L"Animations"), 14, 110, opt[3]);
    combo(T(L"Набор", L"Preset"), 165, 50, {T(L"Свой", L"Custom"), T(L"Производительность", L"Performance"), T(L"Баланс", L"Balanced"), T(L"Качество", L"Quality"), T(L"Выключено", L"Off")}, 0);
    combo(T(L"Стиль", L"Style"), 106, 86, {T(L"Плавное появление", L"Fade + rise"), T(L"Выезд от края", L"Slide"), T(L"Масштабирование", L"Zoom"), T(L"Только прозрачность", L"Fade"), T(L"Пружина", L"Bounce")}, opt[9]);
    combo(T(L"Длительность", L"Duration"), 107, 122, {L"120 ms", L"180 ms", L"240 ms", L"320 ms", L"450 ms"}, opt[10]);
    combo(T(L"Амплитуда", L"Distance"), 108, 158, {L"1", L"2", L"3", L"4", L"5"}, opt[11]);
    sec = 3;
    combo(T(L"Открытие папки", L"Folder opening"), 105, 14, {T(L"Всплывающая панель", L"Popup"), T(L"Выезжающий док", L"Sliding dock")}, opt[7]);
    combo(T(L"Столбцов", L"Columns"), 103, 50, {L"3", L"4", L"5", L"6"}, opt[1] - 3);
    check(T(L"Автосворачивание панели", L"Auto-collapse panel"), 90, 111, opt[4]);
    check(T(L"Выравнивать по сетке", L"Snap to grid"), 120, 113, opt[8]);
    check(T(L"Страницы вместо прокрутки (панель)", L"Pages instead of scrolling"), 150, 148, opt[18]);
    sec = 4;
    button(T(L"Сохранить копию…", L"Export backup…"), 200, 14, 190, 130); button(T(L"Восстановить…", L"Restore…"), 400, 14, 190, 131);
    button(T(L"Открыть журнал ошибок", L"Open error log"), 200, 54, 390, 132); button(T(L"Выход из программы", L"Exit application"), 200, 94, 390, 143);
    Ctl(L"STATIC", L"Desktop Folders " DF_VERSION, 0, 200, 140, 300, 22, 0);
    Ctl(L"STATIC", T(L"Разработчик: Vladislav Ponamarev (qveske)", L"Developer: Vladislav Ponamarev (qveske)"), 0, 200, 166, 390, 22, 0);
    button(L"github.com/qveske", 200, 194, 390, 163);
    button(T(L"Удалить все папки с рабочего стола…", L"Delete all desktop folders…"), 200, 240, 390, 161);
    button(T(L"Перезапустить приложение", L"Restart the application"), 200, 280, 390, 162);
    check(T(L"Проверять обновления", L"Check for updates"), 322, 149, !opt[20]); button(T(L"Проверить сейчас", L"Check now"), 200, 354, 390, 164);
    sec=5;
    Ctl(L"STATIC",T(L"Оформление",L"Appearance"),0,200,14,380,22,0);
    button(T(L"Конструктор темы",L"Theme studio"),200,40,390,171);
    button(T(L"Импорт темы",L"Import theme"),200,78,190,172);
    button(T(L"Экспорт темы",L"Export theme"),400,78,190,173);
    Ctl(L"STATIC",T(L"Рабочее пространство",L"Workspace"),0,200,124,380,22,0);
    button(T(L"Связать с каталогом",L"Link directory"),200,150,190,174);
    button(T(L"Диагностика",L"Diagnostics"),400,150,190,175);
    button(T(L"Недавние запуски",L"Recent launches"),200,188,190,176);
    button(T(L"Данные профилей",L"Profile data"),400,188,190,177);
    Ctl(L"STATIC",T(L"Настройка правил — в меню трея",L"Configure rules from the tray menu"),0,200,245,400,24,0);
    Ctl(L"STATIC",T(L"Ctrl + Alt + K     Поиск программ",L"Ctrl + Alt + K     Application search"),0,200,280,400,24,0);
    Ctl(L"STATIC",T(L"Ctrl + Alt + P     Презентация",L"Ctrl + Alt + P     Presentation mode"),0,200,310,400,24,0);
    Ctl(L"STATIC",T(L"Ctrl + Z / Y        Отмена и повтор в панели",L"Ctrl + Z / Y        Undo and redo in panel"),0,200,340,400,24,0);
    sec = -1; ShowPage(0);
}
static void SettingsCommand(int id) {
    if(id>=171&&id<=177){
        int action[]={220,211,210,201,215,236,216};
        if(id<=173){
            if(MessageBoxW(setWnd,T(L"Применить текущие настройки перед переходом?",L"Apply pending settings before continuing?").c_str(),L"Desktop Folders",MB_OKCANCEL)!=IDOK)return;
            SettingsCommand(IDOK);
        }
        ExtraAction(action[id-171],-1);return;
    }
    if(id==168){
        std::wstring q;if(!Ask(q,T(L"Название параметра",L"Setting name"))||q.empty())return;
        for(HWND child=GetWindow(setWnd,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
            int page=(int)GetWindowLongPtrW(child,GWLP_USERDATA);if(page<0)continue;
            wchar_t name[512]{};GetWindowTextW(child,name,512);
            if(FindStringOrdinal(FIND_FROMSTART,name,-1,q.c_str(),-1,TRUE)>=0){ShowPage(page);return;}
        }
        MessageBeep(MB_ICONWARNING);return;
    }
    if(id==170){
        int saved[24];std::copy(opt,opt+24,saved);
        opt[0]=SendDlgItemMessageW(setWnd,102,CB_GETCURSEL,0,0);
        opt[2]=100-15*SendDlgItemMessageW(setWnd,104,CB_GETCURSEL,0,0);
        opt[23]=SendDlgItemMessageW(setWnd,169,CB_GETCURSEL,0,0);
        opt[17]=SendDlgItemMessageW(setWnd,146,BM_GETCHECK,0,0);
        RefreshSelection();
        MessageBoxW(setWnd,T(L"Посмотри на папки рабочего стола. После закрытия вернётся исходный вид.",L"Check your desktop tiles. Closing restores the previous look.").c_str(),L"Preview",MB_OK);
        std::copy(saved,saved+24,opt);RefreshSelection();return;
    }
    if (id == 160) { HelpWindow(); return; }
    if (id == 164) { CheckUpdates(true); return; }
    if (id == 161) { DeleteAllFolders(); return; }
    if (id == 162) { RestartApp(); return; }
    if (id == 163) { ShellExecuteW(0, L"open", L"https://github.com/qveske/", 0, 0, SW_SHOWNORMAL); return; }
    if (id >= 200) { ShowPage(id - 200); return; }
    if (id == 150 || id == 151) { Preset((int)SendDlgItemMessageW(setWnd, 109, CB_GETCURSEL, 0, 0), id == 150); if (id == 151) { Save(); Rebuild(); Settings(); ShowPage(1); } return; }
    auto get = [](int c, UINT m) { return (int)SendDlgItemMessageW(setWnd, c, m, 0, 0); };
    if (id == 143) DestroyWindow(mainWnd);
    else if (id == 132) { Log(L"Log opened"); ShellExecuteW(0, 0, LogPath().c_str(), 0, 0, SW_SHOWNORMAL); }
    else if (id == 130 || id == 131) {
        wchar_t f[MAX_PATH] = L"DesktopFolders-backup.txt"; OPENFILENAMEW o{sizeof o};
        o.hwndOwner = setWnd; o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.Flags = OFN_OVERWRITEPROMPT;
        if (id == 130) { if (GetSaveFileNameW(&o)) { Save(); CopyFileW(cfg.c_str(), f, FALSE); } }
        else if (GetOpenFileNameW(&o)) {
            if (LoadFile(f)) { Save(); Rebuild(); Hotkeys(true); DestroyWindow(setWnd); setWnd = 0; }
            else UiBox(setWnd, T(L"Файл повреждён.", L"Invalid file.").c_str(), L"Desktop Folders", MB_ICONWARNING);
        }
    } else if (id == 135) {
        for (auto& f : folders) f.customColor = false;
        Save(); Rebuild();
    } else if (id == 133 || id == 134) {
        COLORREF c = (COLORREF)opt[12];
        if (id == 133) { if (!PickColor(c)) return; }
        else {
            std::wstring hex = HexColor(c);
            if (!Ask(hex, T(L"Цвет HEX (#RRGGBB)", L"HEX color (#RRGGBB)"))) return;
            if (!ParseHexColor(hex, c)) { UiBox(setWnd, T(L"Введите цвет в формате #RRGGBB.", L"Enter a color in #RRGGBB format.").c_str(), L"Desktop Folders", MB_ICONWARNING); return; }
        }
        opt[12] = (int)c; Save(); Rebuild();
    } else if (id == IDOK) {
        const int oldTheme = opt[0], oldReveal = opt[16], oldOnly = opt[17];
        ru = get(101, CB_GETCURSEL) == 0; opt[0] = get(102, CB_GETCURSEL); opt[1] = 3 + get(103, CB_GETCURSEL); opt[2] = 100 - 15 * get(104, CB_GETCURSEL);
        opt[23]=get(169,CB_GETCURSEL);opt[21]=get(166,BM_GETCHECK);opt[22]=get(167,BM_GETCHECK);opt[3] = get(110, BM_GETCHECK); opt[4] = get(111, BM_GETCHECK); SetAutoRun(get(112, BM_GETCHECK));
        opt[5] = get(120, HKM_GETHOTKEY); opt[6] = get(121, HKM_GETHOTKEY); opt[7] = get(105, CB_GETCURSEL); opt[8] = get(113, BM_GETCHECK);
        opt[9] = max(0, min(4, get(106, CB_GETCURSEL))); opt[10] = max(0, min(4, get(107, CB_GETCURSEL))); opt[11] = max(0, min(4, get(108, CB_GETCURSEL)));
        for (int k = 0; k < 3; k++) opt[13 + k] = get(140 + k, BM_GETCHECK);
        opt[16] = get(145, BM_GETCHECK); opt[17] = get(146, BM_GETCHECK); opt[18] = get(148, BM_GETCHECK); opt[20] = !get(149, BM_GETCHECK); opt[19] = get(147, BM_GETCHECK);
        // A deliberate global toggle becomes the new default for every folder.
        // Individual overrides are preserved when the global value was not changed.
        if (oldTheme != opt[0]) for (auto& f : folders) f.theme = -1;
        if (oldReveal != opt[16]) for (auto& f : folders) f.reveal = -1;
        if (oldOnly != opt[17]) for (auto& f : folders) f.only = -1;
        if (int p = get(165, CB_GETCURSEL); p > 0) { opt[3] = p != 4; if (p < 4) { const int v[3][3] = {{3, 0, 0}, {0, 2, 2}, {4, 3, 3}}; opt[9] = v[p - 1][0]; opt[10] = v[p - 1][1]; opt[11] = v[p - 1][2]; } }
        DestroyWindow(setWnd); setWnd = 0; Save(); Tray(); Rebuild(); Hotkeys(true);
    }
}
