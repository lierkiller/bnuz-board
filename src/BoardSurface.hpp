// 一块自绘交互面板承载视图切换和整个月历，避免为每个日期创建独立控件。
#pragma once
#include "BoardControls.hpp"
class BoardSurface : public VertexUIControl {
public:
    std::function<void(HRT)> draw;
    std::function<void(int,int)> click;
    void Set(int ax,int ay,int w,int h) { x=ax;y=ay;cx=w;cy=h; }
    virtual VertexUIPos GetCurrentRect() { return {x,y,cx,cy}; }
    virtual void CreateInheritedCtl(HWND h,HRT rt,std::shared_ptr<BoardSurface>) { hwnd_=h;if(draw)draw(rt); }
    virtual int AddEvent(const vinaPoint& pt,vinaEvent e) {
        bool inside=pt.x>=x && pt.x<x+cx && pt.y>=y && pt.y<y+cy;
        if(e==vinaEvent::mouseDown) pressed_=inside;
        if(e==vinaEvent::mouseUp) {
            bool fire=pressed_ && inside; pressed_=false;
            if(fire && click) click(pt.x-x,pt.y-y);
            if(fire) Refresh(hwnd_);
        }
        return 0;
    }
private: bool pressed_=false; HWND hwnd_=nullptr;
};
