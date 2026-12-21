#include <algorithm>
#include <cassert>
#include "../src/dock.h"
int main(){
    for(double dpi:{1.,1.25,1.5,1.75,2.}){
        for(int side:{0,1,2,3}){
            auto root=VisibleDockAnchor(int(76*dpi),int(92*dpi),float(dpi));
            assert(root.mini&&root.pad==0&&root.x==int(14*dpi)&&root.y==int(4*dpi));
            for(bool content:{false,true}){
                auto cell=DockMetrics(side<2?root.w:root.h,int(550*dpi),root.pad,false,content);
                assert(cell.cell==int(48*dpi)&&cell.icon==int(32*dpi));
                assert(cell.cell+2*cell.pad==int(48*dpi));
            }
            int prev=0;
            for(double scale:{.75,1.,1.25,1.5}){
                int cross=int(int((side<2?116:128)*dpi)*scale);
                auto g=VisibleDockAnchor(int(int(116*dpi)*scale),int(int(128*dpi)*scale),float(dpi));assert(!g.mini);auto m=DockMetrics(side<2?g.w:g.h,int(900*dpi),int(8*dpi),false,true);
                assert(m.cell==cross && m.icon>prev && m.icon<m.cell);
                assert(m.cell*m.capacity+2*m.pad<=int(900*dpi));
                prev=m.icon;
                auto small=DockMetrics(cross,int(260*dpi),int(8*dpi),true,true);
                assert(small.capacity>=2 && small.cell*small.capacity+2*small.pad<=int(260*dpi));
                for(int i=0;i<m.capacity;i++){
                    int center=m.pad+i*m.cell+m.cell/2;
                    assert((center-m.pad)/m.cell==i);
                }
            }
        }
    }
}
