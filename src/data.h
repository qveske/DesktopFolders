#pragma once
#include <windows.h>
#include <shlobj.h>
#include <string>
#include <map>
#include <cstdio>
inline bool portable=false;
inline std::wstring DataRoot(){
    wchar_t file[MAX_PATH]{};GetModuleFileNameW(nullptr,file,MAX_PATH);
    auto path=std::wstring(file);path.resize(path.find_last_of(L'\\'));
    portable=GetFileAttributesW((path+L"\\portable.flag").c_str())!=INVALID_FILE_ATTRIBUTES;
    if(portable)return path+L"\\Data";
    SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,0,file);return std::wstring(file)+L"\\DesktopFolders";
}
inline bool RecoverLog(const std::wstring& config,bool prompt){
    auto path=config+L".visibility";auto f=_wfopen(path.c_str(),L"rb");
    if(!f)return GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES;
    std::wstring line;std::map<std::wstring,bool> pending;wchar_t ch;
    while(fread(&ch,sizeof ch,1,f)){
        if(ch!=L'\n'){line+=ch;continue;}
        if(line.size()>1)pending[line.substr(1)]=line.front()==L'+';
        line.clear();
    }
    bool ok=!ferror(f)&&line.empty();fclose(f);
    for(auto& row:pending)if(row.second){
        auto& p=row.first;auto a=GetFileAttributesW(p.c_str());
        if(a==INVALID_FILE_ATTRIBUTES){auto e=GetLastError();if(e!=ERROR_FILE_NOT_FOUND&&e!=ERROR_PATH_NOT_FOUND)ok=false;continue;}
        if(!(a&FILE_ATTRIBUTE_HIDDEN))continue;
        if(prompt&&MessageBoxW(nullptr,(L"Сделать видимым? / Restore visibility?\n"+p).c_str(),L"Desktop Folders",MB_YESNO)!=IDYES){ok=false;continue;}
        a&=~FILE_ATTRIBUTE_HIDDEN;
        if(!SetFileAttributesW(p.c_str(),a?a:FILE_ATTRIBUTE_NORMAL)){ok=false;continue;}
        SHChangeNotify(SHCNE_ATTRIBUTES,SHCNF_PATHW,p.c_str(),0);
    }
    if(ok)DeleteFileW(path.c_str());
    return ok;
}
