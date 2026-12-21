"""Run from the source root with Python 3, PyYAML and a native C++17 compiler."""
import pathlib as pl, subprocess as sp, tempfile, yaml
def read(p): return pl.Path(p).read_text(encoding="utf-8")
for y in pl.Path('.github/workflows').glob('*.yml'):
    obj=yaml.safe_load(read(y))
    for job in obj['jobs'].values():
        for step in job['steps']:
            if 'run' in step: sp.run(['bash','-n'],input=step['run'],text=True,check=True)
    assert 'src/recovery.cpp' in read(y)
for t in pl.Path('themes').glob('*.dftheme'):
    magic,*v=read(t).split()
    assert (magic,len(v)) in [('DFTHEME1',11),('DFTHEME2',22)]
    for value,lo,hi in zip(v,[0,3,40]+[0]*8,[9,6,100,1,4,4,4,16777215,1,1,4]):
        assert lo<=int(value)<=hi
s=read('src/boards.h')
m=read('src/main.cpp')
code='''#include <string>
#include <cwctype>
#include <cwchar>
#include <cassert>
using W=std::wstring;
void CharLowerBuffW(wchar_t* p,size_t n){while(n--){*p=towlower(*p);++p;}}
#define DF_VERSION L"1.0.0"
'''+s[s.index('static bool matches'):s.index('static void programs')]+m[m.index('static bool VersionParts'):m.index('static DWORD WINAPI UpdateThread')]+'''
int main(){
assert(matches(L"abc.JPG",L".jpg;.png"));
assert(matches(L"a.b.cpp",L".CPP"));
assert(!matches(L"abc.jp",L".jpg"));
assert(!matches(L"abc",L".jpg"));
assert(matches(L"abc",L""));
assert(!matches(L"photo.jpg.exe",L".jpg;.png"));
assert(!NewerThan(L"v1.0.0"));
assert(NewerThan(L"v1.0.0",L"1.0.0-beta.2"));
assert(!NewerThan(L"v1.0.0-beta.10"));
assert(!NewerThan(L"v1.0.0-rc.1"));
assert(!NewerThan(L"v1.0.0-beta.1"));
assert(!NewerThan(L"v1.0.0-rc.3",L"1.0.0"));
assert(!NewerThan(L"v1.1.0-unknown"));
assert(!NewerThan(L"v1.1.0-beta.2/invalid"));
assert(NewerThan(L"v1.0.1"));
assert(!NewerThan(L"v0.14.1"));
assert(!NewerThan(L"v1.0.0-beta.2"));
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=d+'/check'
    sp.run(['g++','-std=c++17','-x','c++','-','-o',exe],input=code,text=True,check=True)
    sp.run([exe],check=True)
print('Filter and version assertions, theme ranges, workflow YAML and Bash syntax OK')
