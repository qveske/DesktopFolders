#pragma once
#include "boards.h"
#include "studio.h"
#include "automation.h"
static void ThemeFile(bool save){
    wchar_t file[MAX_PATH]{};OPENFILENAMEW o{sizeof o};o.hwndOwner=mainWnd;o.lpstrFile=file;o.nMaxFile=MAX_PATH;
    o.lpstrFilter=L"Desktop Folders (*.dftheme)\0*.dftheme\0\0";o.lpstrDefExt=L"dftheme";
    o.Flags=OFN_NOCHANGEDIR|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!(save?GetSaveFileNameW(&o):GetOpenFileNameW(&o)))return;
    FILE* f=_wfopen(file,save?L"wb":L"rb");bool ok=f!=nullptr;
    const int keys[]={0,1,2,3,9,10,11,12,16,17,23},low[]={0,3,40,0,0,0,0,0,0,0,0},high[]={9,6,100,1,4,4,4,16777215,1,1,4};
    char magic[16]{};int vals[11]{},advanced[11]{};
    if(f){
        if(save){
            fprintf(f,"DFTHEME2");
            for(int k:keys)fprintf(f," %d",opt[k]);
            for(int k=24;k<35;k++)fprintf(f," %d",opt[k]);ok=!ferror(f);
        }else{
            ok=fscanf(f,"%15s",magic)==1&&(!strcmp(magic,"DFTHEME1")||!strcmp(magic,"DFTHEME2"));
            for(int j=0;j<11&&ok;j++)ok=fscanf(f,"%9d",&vals[j])==1&&vals[j]>=low[j]&&vals[j]<=high[j];
        }
        if(!save&&ok&& !strcmp(magic,"DFTHEME2")){
            const int cap[]={3,5,4,4,4,4,16777215,16777215,16777215,1,7};
            for(int j=0;j<11&&ok;j++)ok=fscanf(f,"%9d",&advanced[j])==1&&advanced[j]>=0&&advanced[j]<=cap[j];
        }
        ok=!fclose(f)&&ok;
    }
    if(!ok)MessageBoxW(mainWnd,T(L"Ошибка файла темы",L"Theme file error").c_str(),L"Desktop Folders",MB_ICONERROR);
    else if(!save){for(int j=0;j<11;j++)opt[keys[j]]=vals[j];std::copy(advanced,advanced+11,opt+24);Changed();}
}
static void ExtraMenu(HMENU root,int i){
    Actions::menu(root);
    auto m=CreatePopupMenu(),sm=CreatePopupMenu(),perf=CreatePopupMenu();
    auto add=[](HMENU h,int id,std::wstring s){AppendMenuW(h,MF_STRING,id,s.c_str());};
    if(i>=0&&folders[i].parent==-1)add(m,221,T(L"Правило добавления файлов…",L"New file rule…"));
    if(i>=0)add(root,200,T(L"Открыть виджет",L"Open widget"));
    add(m,201,T(L"Связать с каталогом…",L"Link directory…"));
    add(sm,202,T(L"Документы",L"Documents"));add(sm,203,T(L"Изображения",L"Pictures"));
    add(sm,204,T(L"Архивы",L"Archives"));add(sm,205,T(L"Исходники",L"Source files"));add(sm,206,T(L"Установщики",L"Installers"));add(sm,207,T(L"Мои расширения…",L"Custom extensions…"));
    AppendMenuW(m,MF_POPUP,(UINT_PTR)sm,T(L"Фильтр рабочего стола",L"Desktop filter").c_str());
    add(m,208,T(L"Программы из меню Пуск",L"Start menu apps"));
    add(m,209,T(L"Скрыть / показать всё",L"Toggle visibility"));
    add(m,220,T(L"Конструктор темы…",L"Theme studio…"));
    add(m,210,T(L"Сохранить тему…",L"Export theme…"));add(m,211,T(L"Загрузить тему…",L"Import theme…"));
    add(perf,212,T(L"Экономичный",L"Economy"));add(perf,213,T(L"Баланс",L"Balanced"));add(perf,214,T(L"Эффекты",L"Effects"));
    AppendMenuW(m,MF_POPUP,(UINT_PTR)perf,T(L"Оформление и эффекты",L"Visual presets").c_str());
    add(m,215,T(L"Диагностика",L"Diagnostics"));add(m,216,T(L"Открыть данные профилей",L"Open profile data"));
    add(m,217,T(L"Снимок настроек",L"Snapshot settings"));add(m,218,T(L"Откатить оформление",L"Undo appearance changes"));
    add(m,219,T(L"История версий",L"Release history"));
    AppendMenuW(root,MF_POPUP,(UINT_PTR)m,T(L"Виджеты и инструменты",L"Widgets and tools").c_str());
}
static void ExtraAction(int c,int i){
    static int previous[35];static bool canUndo=false;static int lastProfile=-1;
    if(c>=231){Actions::run(c);return;}
    if(c==200&&i>=0)Boards::open(i,L"",L"",folders[i].name);
    if(c==201)Boards::link();
    if(c>=202&&c<=207){
        std::wstring masks[]={L".pdf;.doc;.docx;.xlsx;.xls;.txt;.pptx",L".jpg;.jpeg;.gif;.png;.webp;.bmp",L".zip;.rar;.7z;.tar;.gz",L".py;.cpp;.h;.c;.js;.rs",L".exe;.msi",L".mp3;.wav"};
        auto mask=masks[c-202];if(c==207&&!Ask(mask,T(L"Расширения через ;",L"Extensions separated by ;")))return;
        if(!mask.empty())Boards::open(-1,Dir(CSIDL_DESKTOPDIRECTORY),mask,mask);
    }
    if(c==208){
        for(auto b:Boards::live)if(b->dir==L"@apps"){ShowWindow(b->win,SW_SHOW);SetForegroundWindow(b->win);SetFocus(b->edit);return;}
        Boards::open(-1,L"@apps",L"",T(L"Программы",L"Programs"));
    }
    if(c==209)PostMessageW(mainWnd,WM_HOTKEY,1,0);
    if(c==221&&i>=0){
        auto key=L"Rule"+folders[i].uid;auto mask=Boards::read(key,L"mask",L".pdf;.docx");
        if(Ask(mask,T(L"Новые файлы: .pdf;.docx или - для отключения",L"New files: .pdf;.docx or - to disable"))){
            mask.erase(std::remove(mask.begin(),mask.end(),L' '),mask.end());
            Boards::write(key,L"name",folders[i].name);Boards::write(key,L"mask",mask==L"-"?L"":mask);
        }
    }
    if(c==220)Studio();
    if(c==210)ThemeFile(true);
    if(c>=211&&c<=214){
        std::copy(opt,opt+35,previous);canUndo=true;lastProfile=profile;
        if(c==211){ThemeFile(false);return;}
        opt[0]=c==212?3:c==213?1:5;opt[3]=c!=212;opt[10]=c==214?3:2;opt[11]=c==214?4:2;
        opt[2]=c==212?100:85;Changed();
    }
    if(c==215){
        auto h=GetCurrentProcess();PROCESS_MEMORY_COUNTERS pm{};GetProcessMemoryInfo(h,&pm,sizeof pm);
        std::wstring msg=L"Desktop Folders " DF_VERSION L"\nRAM (working set): "+std::to_wstring(pm.WorkingSetSize/1048576)+L" MiB\nGDI: "+std::to_wstring(GetGuiResources(h,0))+L"    USER: "+std::to_wstring(GetGuiResources(h,1))+L"\nWidgets: "+std::to_wstring(Boards::live.size())+L"\n"+cfg;
        wchar_t sample[100]{};swprintf(sample,100,L"\nCPU: %.2f %%   ·   Icon cache: %u",processCpu,(unsigned)cache.size());msg+=sample;
        MessageBoxW(mainWnd,msg.c_str(),L"Desktop Folders",MB_OK);
    }
    if(c==216)ShellExecuteW(mainWnd,L"open",cfg.substr(0,cfg.find_last_of(L'\\')).c_str(),0,0,SW_SHOW);
    if(c==217){Save();auto dest=cfg+L"."+std::to_wstring(_time64(0))+L".snapshot";bool ok=CopyFileW(cfg.c_str(),dest.c_str(),TRUE);MessageBoxW(mainWnd,ok?dest.c_str():L"Snapshot failed",L"Desktop Folders",MB_OK);}
    if(c==218&&canUndo&&profile==lastProfile){for(int k:{0,1,2,3,9,10,11,12,16,17,23})opt[k]=previous[k];std::copy(previous+24,previous+35,opt+24);canUndo=false;Changed();}
    if(c==219)ShellExecuteW(0,L"open",L"https://github.com/qveske/DesktopFolders/releases",0,0,SW_SHOW);
}
static void Layout(const std::wstring& signature,bool restore){
    unsigned hash=2166136261u;for(auto ch:signature)hash=(hash^ch)*16777619u;
    std::wstring section=L"Display"+std::to_wstring(hash);
    for(auto& f:folders){
        auto key=f.uid;if(f.parent!=-1)continue;
        if(!restore){Boards::write(section,key,std::to_wstring(f.x)+L" "+std::to_wstring(f.y));Boards::write(section,key+L"name",f.name);}
        else if(!Boards::read(section,key).empty()){
            int x,y;if(swscanf(Boards::read(section,key).c_str(),L"%d %d",&x,&y)==2&&MonitorFromPoint({x,y},MONITOR_DEFAULTTONULL)){f.x=x;f.y=y;}
        }
    }
}
