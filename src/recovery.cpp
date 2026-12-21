#include "data.h"
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    auto lock=CreateMutexW(nullptr,TRUE,L"DesktopFolders.Single");
    if(!lock||GetLastError()==ERROR_ALREADY_EXISTS){
        MessageBoxW(nullptr,L"Сначала закрой Desktop Folders. / Exit Desktop Folders first.",L"Recovery",MB_ICONWARNING);return 1;
    }
    auto root=DataRoot();bool ok=true;
    for(int n=0;n<6;n++)if(!RecoverLog(root+L"\\config"+(n?std::to_wstring(n+1):L"")+L".txt",true))ok=false;
    MessageBoxW(nullptr,ok?L"Журналы проверены. / Journals checked.":L"Есть пропущенные записи. / Some entries were skipped.",L"Desktop Folders Recovery",MB_OK);
    return ok?0:2;
}
