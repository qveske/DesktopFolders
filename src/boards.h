#pragma once
// Read-only views. Never import external files into the hidden-original model.
#include <atomic>
namespace Boards {
using W=std::wstring;
using Rows=std::vector<std::pair<W,W>>;
struct Job {
    W dir,mask;
    Rows rows;
    std::atomic<bool> done{false},stop{false};
    bool failed=false;
};
struct Board {
    std::shared_ptr<Job> job;
    Rows source;
    size_t page=0;
    HWND prev{},next{};
    ULONGLONG rescan=0;
    bool offline=false;
    ~Board(){if(job)job->stop=true;}
    HWND win{},list{},edit{};
    W title,dir,mask,section,uid;
    int group=-1;
    std::vector<W> paths;
    std::vector<std::pair<W,W>> snapshot;
    bool initialized=false;
};
static std::vector<Board*> live;
static W ini(){return cfg+L".views.ini";}
static W read(W s,W k,W fallback=L""){
    wchar_t b[2048]{};
    GetPrivateProfileStringW(s.c_str(),k.c_str(),fallback.c_str(),b,2048,ini().c_str());return b;
}
static void write(W s,W k,W v){WritePrivateProfileStringW(s.c_str(),k.c_str(),v.c_str(),ini().c_str());}
static bool matches(W file,W mask){
    if(mask.empty())return true;
    auto d=file.find_last_of(L'.');if(d==W::npos)return false;
    W ext=file.substr(d);CharLowerBuffW(ext.data(),ext.size());CharLowerBuffW(mask.data(),mask.size());
    return (L";"+mask+L";").find(L";"+ext+L";")!=W::npos;
}
static void programs(const W& dir,int depth,std::vector<std::pair<W,W>>& apps){
    WIN32_FIND_DATAW f{};HANDLE h=FindFirstFileW((dir+L"\\*").c_str(),&f);
    if(h==INVALID_HANDLE_VALUE)return;
    do{
        W n=f.cFileName;
        if(n==L"."||n==L".."||(f.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_HIDDEN)))continue;
        W path=dir+L"\\"+n;
        if(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){if(depth<8)programs(path,depth+1,apps);}
        else if(matches(n,L".lnk;.url;.exe"))apps.emplace_back(n.substr(0,n.find_last_of(L'.')),path);
    }while(FindNextFileW(h,&f));FindClose(h);
}
static DWORD WINAPI scan(void* raw){
    std::unique_ptr<std::shared_ptr<Job>> owner((std::shared_ptr<Job>*)raw);
    auto& j=**owner;
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(j.dir==L"@apps"){
        for(int k:{CSIDL_COMMON_PROGRAMS,CSIDL_PROGRAMS})if(!j.stop)programs(Dir(k),0,j.rows);
    }else{
        WIN32_FIND_DATAW f{};HANDLE h=FindFirstFileW((j.dir+L"\\*").c_str(),&f);
        if(h!=INVALID_HANDLE_VALUE){
            do{
                if(j.stop)break;
                if(f.dwFileAttributes&(FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM))continue;
                W n=f.cFileName;
                if(n!=L"."&&n!=L".."&&matches(n,j.mask))j.rows.emplace_back(n,j.dir+L"\\"+n);
            }while(FindNextFileW(h,&f));
            j.failed=!j.stop&&GetLastError()!=ERROR_NO_MORE_FILES;
            FindClose(h);
        }else j.failed=GetLastError()!=ERROR_FILE_NOT_FOUND;
    }
    if(!j.stop)std::sort(j.rows.begin(),j.rows.end());
    CoUninitialize();j.done=true;return 0;
}
static void beginScan(Board& b){
    if(b.job||b.dir.empty()||b.dir==L"@recent"||GetTickCount64()<b.rescan)return;
    b.job=std::make_shared<Job>();b.job->dir=b.dir;b.job->mask=b.mask;
    auto arg=new std::shared_ptr<Job>(b.job);
    HANDLE h=CreateThread(nullptr,0,scan,arg,0,nullptr);
    if(h){CloseHandle(h);SetTimer(b.win,2,120,nullptr);}
    else{delete arg;b.job.reset();b.rescan=GetTickCount64()+5000;}
}
static void remember(const W& path){
    if(read(L"History",L"enabled")!=L"1")return;
    W last=path;
    for(int i=0;i<20;i++){
        auto key=std::to_wstring(i),prev=read(L"History",key);
        write(L"History",key,last);if(prev.empty()||prev==path)break;last=prev;
    }
}
static void refresh(Board& b){
    wchar_t q[256]{};GetWindowTextW(b.edit,q,256);
    std::vector<std::pair<W,W>> rows;
    auto append=[&](W name,W path){
        if(!*q||FindStringOrdinal(FIND_FROMSTART,name.c_str(),-1,q,-1,TRUE)>=0)rows.emplace_back(name,path);
    };
    if(b.dir.empty()){
        b.group=-1;
        for(int j=0;j<int(folders.size());j++)if(folders[j].uid==b.uid){b.group=j;break;}
        if(b.group>=0){
            auto& g=folders[b.group];
            if(b.title!=g.name){b.title=g.name;write(b.section,L"title",b.title);}
            for(auto& it:g.items)append(it.title,it.path);
        }
    }else if(b.dir==L"@recent"){
        for(int n=0;n<20;n++){
            auto path=read(L"History",std::to_wstring(n));
            if(!path.empty())append(path.substr(path.find_last_of(L"\\")+1),path);
        }
    }else{
        for(auto& row:b.source)append(row.first,row.second);
    }
    const size_t count=rows.size(),limit=96;
    b.page=min(b.page,count?(count-1)/limit:size_t(0));
    EnableWindow(b.prev,b.page>0);EnableWindow(b.next,(b.page+1)*limit<count);
    W status=b.offline?T(L"Недоступно",L"Offline"):(!b.initialized&&b.job?L"…":std::to_wstring(count));
    if(count>limit)status+=L"    "+std::to_wstring(b.page+1)+L"/"+std::to_wstring((count+limit-1)/limit);
    SetWindowTextW(b.win,(b.title+L"   ·   "+status).c_str());
    if(count>limit)rows=Rows(rows.begin()+b.page*limit,rows.begin()+min(count,(b.page+1)*limit));
    if(b.initialized&&rows==b.snapshot)return;
    b.initialized=true;b.snapshot=rows;

    SendMessageW(b.list,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(b.list);b.paths.clear();
    for(auto& row:rows){
        SHFILEINFOW fi{};auto images=SHGetFileInfoW(row.second.c_str(),0,&fi,sizeof fi,SHGFI_SYSICONINDEX|SHGFI_LARGEICON);
        if(images&&!ListView_GetImageList(b.list,LVSIL_NORMAL))ListView_SetImageList(b.list,(HIMAGELIST)images,LVSIL_NORMAL);
        LVITEMW it{};it.mask=LVIF_TEXT|LVIF_IMAGE;it.iItem=int(b.paths.size());it.pszText=row.first.data();it.iImage=fi.iIcon;
        if(ListView_InsertItem(b.list,&it)>=0)b.paths.push_back(row.second);
    }
    SendMessageW(b.list,WM_SETREDRAW,TRUE,0);InvalidateRect(b.list,nullptr,TRUE);
}
static void launch(Board& b,bool locate){
    int i=ListView_GetNextItem(b.list,-1,LVNI_SELECTED);
    if(i<0||i>=int(b.paths.size()))return;
    if(locate)ShellExecuteW(b.win,L"open",L"explorer.exe",(L"/select,\""+b.paths[i]+L"\"").c_str(),0,SW_SHOW);
    else if((INT_PTR)ShellExecuteW(b.win,L"open",b.paths[i].c_str(),0,0,SW_SHOWNORMAL)>32)remember(b.paths[i]);
}
static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM l){
    if(m==WM_NCCREATE)SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCTW*)l)->lpCreateParams);
    auto p=(Board*)GetWindowLongPtrW(w,GWLP_USERDATA);
    if(!p)return DefWindowProcW(w,m,a,l);
    Board& b=*p;
    if(m==WM_CREATE){
        b.win=w;
        b.edit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,0,0,1,1,w,0,0,0);
        SendMessageW(b.edit,EM_SETCUEBANNER,TRUE,(LPARAM)(ru?L"Поиск…":L"Filter…"));
        b.prev=CreateWindowW(L"BUTTON",L"‹",WS_CHILD|WS_VISIBLE,0,0,1,1,w,(HMENU)80,0,0);
        b.next=CreateWindowW(L"BUTTON",L"›",WS_CHILD|WS_VISIBLE,0,0,1,1,w,(HMENU)81,0,0);
        b.list=CreateWindowW(WC_LISTVIEWW,L"",WS_CHILD|WS_VISIBLE|LVS_ICON|LVS_AUTOARRANGE|LVS_SHAREIMAGELISTS|LVS_SINGLESEL,0,0,1,1,w,0,0,0);
        for(HWND child:{b.list,b.edit})SendMessageW(child,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE);
        ListView_SetExtendedListViewStyle(b.list,LVS_EX_DOUBLEBUFFER);
        ListView_SetBkColor(b.list,RGB(28,33,45));ListView_SetTextBkColor(b.list,CLR_NONE);ListView_SetTextColor(b.list,RGB(239,243,255));
        SetTimer(w,1,3000,0);return 0;
    }
    if(m==WM_DPICHANGED){
        auto r=(RECT*)l;SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE|SWP_NOZORDER);return 0;
    }
    if(m==WM_SIZE&&b.list){int width=max(0,int(LOWORD(l))-S(64));MoveWindow(b.edit,0,0,width,S(28),TRUE);
        MoveWindow(b.prev,width,0,S(32),S(28),TRUE);MoveWindow(b.next,width+S(32),0,S(32),S(28),TRUE);MoveWindow(b.list,0,S(28),LOWORD(l),max(0,int(HIWORD(l))-S(28)),TRUE);return 0;}
    if(m==WM_COMMAND&&LOWORD(a)==IDOK){if(ListView_GetItemCount(b.list)){ListView_SetItemState(b.list,0,LVIS_SELECTED,LVIS_SELECTED);launch(b,false);}return 0;}
    if(m==WM_EXITSIZEMOVE){RECT r;GetWindowRect(w,&r);write(b.section,L"bounds",std::to_wstring(r.left)+L" "+std::to_wstring(r.top)+L" "+std::to_wstring(r.right-r.left)+L" "+std::to_wstring(r.bottom-r.top));}
    if(m==WM_COMMAND&&(LOWORD(a)==80||LOWORD(a)==81)){
        if(LOWORD(a)==81)b.page++;else if(b.page)b.page--;refresh(b);return 0;
    }
    if(m==WM_TIMER&&a==2){
        if(b.job&&b.job->done){
            KillTimer(w,2);b.offline=b.job->failed;
            if(!b.offline)b.source.swap(b.job->rows);
            b.job.reset();b.rescan=GetTickCount64()+(b.dir==L"@apps"?60000:2600);
            refresh(b);
        }return 0;
    }
    if(m==WM_TIMER&&a==1&&IsWindowVisible(w)){
        beginScan(b);if(b.dir.empty()||b.dir==L"@recent")refresh(b);return 0;
    }
    if(m==WM_COMMAND&&HIWORD(a)==EN_CHANGE&&b.list){b.page=0;refresh(b);return 0;}
    if(m==WM_NOTIFY&&((NMHDR*)l)->hwndFrom==b.list&&((NMHDR*)l)->code==LVN_KEYDOWN){
        auto key=((NMLVKEYDOWN*)l)->wVKey;
        if((GetKeyState(VK_CONTROL)&0x8000)&&(key==VK_LEFT||key==VK_RIGHT)&&b.dir.empty()&&!GetWindowTextLengthW(b.edit)){
            int idx=ListView_GetNextItem(b.list,-1,LVNI_SELECTED);
            if(idx<0||idx>=int(b.paths.size()))return 0;
            for(auto& g:folders)if(g.uid==b.uid){
                int pos=int(b.page*96)+idx,to=pos+(key==VK_LEFT?-1:1);
                if(pos>=int(g.items.size())||g.items[pos].path!=b.paths[idx]||to<0||to>=int(g.items.size()))break;
                std::swap(g.items[pos],g.items[to]);Save();b.page=to/96;
                refresh(b);RefreshSelection();ListView_SetItemState(b.list,to%96,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);break;
            }
            return 0;
        }
    }
    if(m==WM_NOTIFY&&((NMHDR*)l)->hwndFrom==b.list){
        UINT code=((NMHDR*)l)->code;
        if((code==NM_DBLCLK||code==NM_RCLICK)&&((NMITEMACTIVATE*)l)->iItem<0)return 0;
        if(code==NM_DBLCLK||code==NM_RETURN||code==NM_RCLICK){launch(b,code==NM_RCLICK);return 0;}
    }
    if(m==WM_CLOSE)write(b.section,L"open",L"0");
    if(m==WM_NCDESTROY){live.erase(std::remove(live.begin(),live.end(),p),live.end());SetWindowLongPtrW(w,GWLP_USERDATA,0);delete p;}
    return DefWindowProcW(w,m,a,l);
}
static void open(int g,W dir,W mask,W title,W sec=L""){
    bool restoring=!sec.empty();
    if(sec.empty()){
        for(int i=1;i<=24;i++){W k=L"View"+std::to_wstring(i);if(read(k,L"open")!=L"1"){sec=k;break;}}
        if(sec.empty())return;
    }
    WNDCLASSW c{};c.hInstance=GetModuleHandleW(0);c.lpfnWndProc=proc;c.lpszClassName=L"DFBoard";c.hCursor=LoadCursorW(0,IDC_ARROW);RegisterClassW(&c);
    auto b=new Board{};b->group=g;b->title=title;b->dir=dir;b->mask=mask;b->section=sec;
    if(dir.empty()){
        if(restoring)b->uid=read(sec,L"uid");
        if(b->uid.empty()){
            if(g>=0&&g<int(folders.size())&&folders[g].name==title)b->uid=folders[g].uid;
            else for(auto& f:folders)if(f.name==title){b->uid=f.uid;break;}
        }
        write(sec,L"uid",b->uid);
    }else write(sec,L"uid",L"");
    int x=S(120),y=S(110),cx=S(420),cy=S(320);
    swscanf(read(sec,L"bounds").c_str(),L"%d %d %d %d",&x,&y,&cx,&cy);
    POINT pt{x,y};if(!MonitorFromPoint(pt,MONITOR_DEFAULTTONULL)){x=100;y=100;}
    HWND w=CreateWindowExW(WS_EX_TOOLWINDOW,c.lpszClassName,title.c_str(),WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME,x,y,std::clamp(cx,180,5000),std::clamp(cy,120,4000),0,0,c.hInstance,b);
    if(!w)return;
    live.push_back(b);write(sec,L"title",title);write(sec,L"dir",dir);write(sec,L"mask",mask);write(sec,L"group",std::to_wstring(g));write(sec,L"open",L"1");
    beginScan(*b);refresh(*b);if(dir==L"@apps"){ShowWindow(w,SW_SHOW);SetForegroundWindow(w);SetFocus(b->edit);return;}SetWindowPos(w,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|(hidden?0:SWP_SHOWWINDOW));
}
static void restore(){
    for(int i=1;i<=24;i++){
        W k=L"View"+std::to_wstring(i);if(read(k,L"open")!=L"1")continue;
        if(read(k,L"dir")==L"@apps"){write(k,L"open",L"0");continue;}
        open(_wtoi(read(k,L"group").c_str()),read(k,L"dir"),read(k,L"mask"),read(k,L"title"),k);
    }
}
static void closeAll(){while(!live.empty())DestroyWindow(live.back()->win);}
static void sync(){for(auto b:live)ShowWindow(b->win,hidden||(fullscr&&MonitorFromWindow(b->win,MONITOR_DEFAULTTONEAREST)==fullMon)?SW_HIDE:SW_SHOWNOACTIVATE);}
static void link(){
    BROWSEINFOW bi{};bi.hwndOwner=mainWnd;bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
    auto id=SHBrowseForFolderW(&bi);if(!id)return;wchar_t path[MAX_PATH]{};
    if(SHGetPathFromIDListW(id,path))open(-1,path,L"",path);CoTaskMemFree(id);
}
}
