#pragma once
// All dimensions here are physical pixels. Use the root tile even in subfolders.
struct DockLayout { int cell,icon,pad,capacity; };
inline DockLayout DockMetrics(int cross,int available,int pad,bool back,bool content){
    int required=back&&content?2:1;
    int cell=std::max(1,std::min(cross,(available-2*pad)/required));
    return {cell,std::max(1,(cell*2+1)/3),pad,std::max(1,(available-2*pad)/cell)};
}
struct DockAnchor {int x,y,w,h,pad;bool mini;};
inline DockAnchor VisibleDockAnchor(int width,int height,float dpi){
    auto s=[dpi](int n){return int(n*dpi);};
    if(width==s(76)&&height==s(92))
        return {s(14),s(4),s(48),s(48),0,true};
    return {0,0,width,height,s(8),false};
}
