#pragma once
static void SetProfile(int);
namespace Actions {
using W=std::wstring;
static W path(){return DataRoot()+L"\\rules.ini";}
static W setting(const W& key){
    wchar_t result[1024]{};
    GetPrivateProfileStringW(L"Desktop",key.c_str(),L"",result,1024,path().c_str());return result;
}
static void put(const W& k,const W& v){
    if(!WritePrivateProfileStringW(L"Desktop",k.c_str(),v.c_str(),path().c_str()))Log(L"Rule save failed");
}
static W target(int i){return L"Profile"+std::to_wstring(i);}
static bool safe(){return wcsstr(GetCommandLineW(),L"--safe")!=nullptr;}
static bool presenting=false,wasHidden=false;
static HWND nativeIcons=nullptr;
static void present(bool enable){
    if(enable==presenting)return;
    presenting=enable;
    if(enable){
        wasHidden=hidden;
        HWND v=DesktopListView();
        if(setting(L"Icons")==L"1"&&v&&IsWindowVisible(v)){
            put(L"RestoreIcons",L"1");nativeIcons=v;ShowWindowAsync(v,SW_HIDE);
        }
    }else if(nativeIcons){
        if(nativeIcons==DesktopListView())ShowWindowAsync(nativeIcons,SW_SHOWNOACTIVATE);
        put(L"RestoreIcons",L"0");nativeIcons=nullptr;
    }
    if(hidden!=(enable||wasHidden)){
        hidden=enable||wasHidden;CloseAllPanels();Boards::sync();
        for(auto t:tiles)if(t)ShowWindow(t,hidden||(fullscr&&MonitorFromWindow(t,MONITOR_DEFAULTTONEAREST)==fullMon)?SW_HIDE:SW_SHOWNOACTIVATE);
    }
}
static void update(){
    // Called only by the outer message loop, never inside a modal menu.
    static HWND last=nullptr;
    static DWORD pidLast=0;
    HWND fg=GetForegroundWindow();DWORD pid=0;GetWindowThreadProcessId(fg,&pid);
    if(!fg||!pid||pid==GetCurrentProcessId()||safe()||presenting||setWnd||GetCapture()||editGroup>=0||open_>=0)return;
    if(last==fg&&pidLast==pid)return;last=fg;pidLast=pid;
    if(setting(L"Enabled")!=L"1")return;
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!h)return;
    wchar_t exe[1024]{};DWORD len=1024;
    BOOL ok=QueryFullProcessImageNameW(h,0,exe,&len);CloseHandle(h);if(!ok)return;
    for(int i=0;i<6;i++)if(!_wcsicmp(setting(target(i)).c_str(),exe)){SetProfile(i);break;}
}
static void menu(HMENU root){
    HMENU m=CreatePopupMenu(),rules=CreatePopupMenu();
    auto add=[](HMENU dst,int id,W label,bool check=false){AppendMenuW(dst,MF_STRING|(check?MF_CHECKED:0),id,label.c_str());};
    add(rules,231,T(L"По активному окну",L"Follow foreground app"),setting(L"Enabled")==L"1");
    const W names[]={T(L"Повседневный",L"Everyday"),T(L"Игровой",L"Gaming"),T(L"Рабочий",L"Work"),T(L"Учёба",L"Study"),T(L"Стрим",L"Streaming"),T(L"Минимализм",L"Minimal")};
    for(int j=0;j<6;j++){
        W exe=setting(target(j));
        add(rules,240+j,names[j]+L"   ·   "+(exe.empty()?L"…":exe.substr(exe.find_last_of(L"\\")+1)));
    }
    add(rules,232,T(L"Очистить правила",L"Clear rules"));
    AppendMenuW(m,MF_POPUP,(UINT_PTR)rules,T(L"Автопрофили",L"Automatic profiles").c_str());
    add(m,233,T(L"Презентация   Ctrl+Alt+P",L"Presentation   Ctrl+Alt+P"),presenting);
    add(m,234,T(L"В презентации скрывать значки Windows",L"Hide Windows icons in presentation"),setting(L"Icons")==L"1");
    add(m,235,T(L"Запоминать запуски",L"Record launches"),Boards::read(L"History",L"enabled")==L"1");
    add(m,236,T(L"Недавние запуски",L"Recent launches"));
    add(m,237,T(L"Очистить историю",L"Clear history"));
    add(m,238,T(L"Канал обновлений · Beta",L"Beta update channel"),setting(L"Beta")==L"1");
    add(m,239,T(L"Отменить действие",L"Undo"));
    add(m,246,T(L"Повторить действие",L"Redo"));
    AppendMenuW(root,MF_POPUP,(UINT_PTR)m,T(L"Автоматизация и история",L"Automation and history").c_str());
}
static void run(int c){
    if(c>=240&&c<246){
        wchar_t file[MAX_PATH]{};OPENFILENAMEW o{sizeof o};o.hwndOwner=mainWnd;
        o.lpstrFilter=L"Application (*.exe)\0*.exe\0\0";o.lpstrFile=file;o.nMaxFile=MAX_PATH;o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(GetOpenFileNameW(&o)){
            for(int i=0;i<6;i++)if(!_wcsicmp(file,setting(target(i)).c_str()))put(target(i),L"");
            put(target(c-240),file);put(L"Enabled",L"1");
        }
    }
    if(c==231)put(L"Enabled",setting(L"Enabled")==L"1"?L"0":L"1");
    if(c==232&&MessageBoxW(mainWnd,T(L"Стереть привязки приложений?",L"Remove app rules?").c_str(),L"Desktop Folders",MB_YESNO)==IDYES){
        for(int i=0;i<6;i++)put(target(i),L"");put(L"Enabled",L"0");
    }
    if(c==233)present(!presenting);
    if(c==234)put(L"Icons",setting(L"Icons")==L"1"?L"0":L"1");
    if(c==235)Boards::write(L"History",L"enabled",Boards::read(L"History",L"enabled")==L"1"?L"0":L"1");
    if(c==236)Boards::open(-1,L"@recent",L"",T(L"Недавние",L"Recent"));
    if(c==237){for(int i=0;i<20;i++)Boards::write(L"History",std::to_wstring(i),L"");for(auto b:Boards::live)if(b->dir==L"@recent")Boards::refresh(*b);}
    if(c==238)put(L"Beta",setting(L"Beta")==L"1"?L"0":L"1");
    if(c==239||c==246){
        CloseAllPanels();if(!UndoStep(c==246)){MessageBeep(MB_ICONINFORMATION);return;}
        selectedFolders.clear();Rebuild();Tray();Hotkeys(false);
    }
}
}
