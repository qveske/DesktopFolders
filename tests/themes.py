"""Exercise both revisions of the actual theme codec, without the file picker."""
from pathlib import Path
import tempfile,subprocess
s=Path("src/extras.h").read_text()
code=r'''
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
int opt[35]{};
bool codec(const char* path,bool save){
FILE* f=fopen(path,save?"wb":"rb");bool ok=f!=nullptr;
'''+s[s.index('    const int keys'):s.index('    if(!ok)MessageBoxW')]+s[s.index('    if(!ok)MessageBoxW'):s.index('static void ExtraMenu')].split('else if(!save)')[1].replace('Changed();}', '}',1).replace('\n}', '\nreturn true;\n}',1).replace('{for(int j=0;', 'if(!ok)return false; if(!save){for(int j=0;',1)+r'''
int main(int argc,char** argv){
for(int j=1;j<argc;j++){
    assert(codec(argv[j],false));
    if(opt[24]==0){opt[24]=2;opt[25]=5;opt[34]=7;}
    int expected[35];std::copy(opt,opt+35,expected);
    assert(codec("temp.dftheme",true));std::fill(opt,opt+35,0);
    assert(codec("temp.dftheme",false));assert(std::equal(opt,opt+35,expected));
}
FILE* f=fopen("bad","wb");fprintf(f,"DFTHEME2 2 4 100 1 4 4 4 0 0 0 0 99");fclose(f);
assert(!codec("bad",false));
}
'''
with tempfile.TemporaryDirectory() as d:
    subprocess.run(['g++','-std=c++17','-x','c++','-','-o',d+'/themes'],input=code,text=True,check=True)
    subprocess.run([d+'/themes',*[str(p.resolve()) for p in Path("themes").glob("*.dftheme")]],cwd=d,check=True)
print('Legacy themes, export, re-import and invalid theme rejection OK')
