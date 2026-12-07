// 贴边几何独立于窗口：收起为屏幕内的窄条，避免在相邻显示器泄露内容。
#pragma once
#include <Windows.h>
#include <algorithm>
#include <cstdlib>
#include <cmath>

namespace BoardDock {
    enum Edge { None, Left, Right, Top };
    struct Position { Edge edge=None; RECT expanded{}; };
    inline bool CoversMonitor(RECT client,RECT monitor) {
        return client.left<=monitor.left && client.top<=monitor.top &&
            client.right>=monitor.right && client.bottom>=monitor.bottom;
    }
    inline Position Snap(RECT r, RECT area,int distance) {
        Position p{None,r};
        const int l=std::abs(r.left-area.left),rt=std::abs(r.right-area.right),t=std::abs(r.top-area.top);
        int nearest=distance+1;
        if(l<nearest) { p.edge=Left; nearest=l; }
        if(rt<nearest) { p.edge=Right; nearest=rt; }
        if(t<nearest) { p.edge=Top; nearest=t; }
        const int w=r.right-r.left,h=r.bottom-r.top;
        if(p.edge==Left) r.left=area.left;
        if(p.edge==Right) r.left=area.right-w;
        if(p.edge==Top) r.top=area.top;
        if(p.edge!=None) {
            r.left=std::clamp<int>(r.left,area.left,(std::max<int>)(area.left,area.right-w));
            r.top=std::clamp<int>(r.top,area.top,(std::max<int>)(area.top,area.bottom-h));
        }
        r.right=r.left+w; r.bottom=r.top+h; p.expanded=r; return p;
    }
    inline RECT Collapsed(RECT r,Edge edge,int strip) {
        if(edge==Left) r.right=r.left+strip;
        if(edge==Right) r.left=r.right-strip;
        if(edge==Top) r.bottom=r.top+strip;
        return r;
    }
    inline RECT Reveal(RECT full,Edge edge,int extent) {
        const int maximum=edge==Top?full.bottom-full.top:full.right-full.left;
        return Collapsed(full,edge,std::clamp(extent,1,maximum));
    }
    inline POINT ContentOffset(Edge edge,int width,int height,int extent) {
        return {edge==Left?extent-width:0,edge==Top?extent-height:0};
    }
    inline int AnimateExtent(int from,int to,ULONGLONG elapsed,ULONGLONG duration) {
        if(!duration || elapsed>=duration)return to;
        const double t=(double)elapsed/(double)duration;
        // 两端速度均为零；反向时从当前尺寸接续，不跳回动画起点。
        const double eased=t*t*(3.0-2.0*t);
        return (int)std::lround(from+(to-from)*eased);
    }
}
