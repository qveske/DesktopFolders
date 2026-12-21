"""Portable model tests. Exercise real serializers, replacing Win32 file IO with memory."""
from pathlib import Path
import tempfile,subprocess
s=Path('src/store.h').read_text()
model=s[s.index('struct Item'):s.index('inline std::wstring LogPath')]
model=model[:model.index("inline std::wstring NewFolderId")]+model[model.index("struct Group"):]
model+= 'inline bool LoadFile(const std::wstring& s){\n'+s[s.index('    if (s.rfind'):s.index('    if(!baselineOnly)')]
model+='    if(!baselineOnly)disk=s;\n'+s[s.index('    if(replay||'):]
code=r'''
#include <algorithm>
#include <cassert>
#include <cwchar>
#include <string>
#include <vector>
#include <cstdlib>
using COLORREF=unsigned;
#define RGB(a,b,c) (a+b*256+c*65536)
int _wtoi(const wchar_t* t){return std::wcstol(t,nullptr,10);}
long long _wtoi64(const wchar_t* t){return std::wcstoll(t,nullptr,10);}
std::wstring disk;
std::wstring NewFolderId(){static int seq=0;return std::to_wstring(++seq);}
'''+model+r'''
int main(){
    std::wstring old=L"DF1\nL\tru\nO\t5\t5\t100\t1";
    for(int i=4;i<24;i++)old+=L"\t0";
    old+=L"\nF\t10\t20\tИгры\t-1\t-1\t\t1\t0\t0\t0\t-1\t-1\nI\tgame.lnk\tИгра\t42\t1\nF\t10\t20\tИгры\t-1\t-1\t\t1\t0\t0\t0\t-1\t-1\nEND\n";
    opt[24]=2;assert(LoadFile(old)&&opt[24]==0&&folders.size()==2);
    auto uid=folders[0].uid;assert(uid!=folders[1].uid);
    assert(folders[0].items[0].hid==1&&folders[0].items[0].used==42);
    opt[25]=5;opt[34]=7;folders[0].name=L"Games";
    Save();assert(LoadFile(disk)&&opt[25]==5&&opt[34]==7);
    assert(folders[0].uid==uid&&folders[0].name==L"Games");
    StartHistory();folders[0].x=71;Save();assert(UndoStep(false)&&folders[0].x==10);
    assert(UndoStep(true)&&folders[0].x==71);
    folders[0].items[0].used=500;Save();assert(history.size()==2);
    folders[0].items.clear();Save();assert(!UndoStep(false));
    for(int n=0;n<40;n++){folders[0].x=n;Save();}
    assert(history.size()==16);
    assert(!LoadFile(L"DF1\nF\t0"));
}
'''
with tempfile.TemporaryDirectory() as d:
    subprocess.run(['g++','-std=c++17','-x','c++','-','-o',d+'/model'],input=code,text=True,check=True)
    subprocess.run([d+'/model'],check=True)
print('Legacy model, UTF names, group identity, round trip and undo boundary OK')
