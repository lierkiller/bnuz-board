// 临时创建系统日历／时间控件，关闭后释放，不增加常驻窗口。
#pragma once
#include "BoardSchedule.hpp"
#include <CommCtrl.h>
#pragma comment(lib,"comctl32.lib")
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace BoardDatePicker {
    struct Result { bool accepted=false; std::wstring date; int minute=-1; };
    struct State {
        Result result; HWND calendar=nullptr,time=nullptr,allDay=nullptr; HFONT font=nullptr;
        bool finished=false;
    };
    inline LRESULT CALLBACK Proc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
        auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {
            s=static_cast<State*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(s));
        }
        if(!s) return DefWindowProcW(h,msg,wp,lp);
        if(msg==WM_COMMAND) {
            const int id=LOWORD(wp);
            if(id==101) EnableWindow(s->time,SendMessageW(s->allDay,BM_GETCHECK,0,0)!=BST_CHECKED);
            if(id==IDOK) {
                SYSTEMTIME d{},t{};
                MonthCal_GetCurSel(s->calendar,&d); DateTime_GetSystemtime(s->time,&t);
                s->result={true,BoardSchedule::DateOf(d.wYear,d.wMonth,d.wDay),
                    SendMessageW(s->allDay,BM_GETCHECK,0,0)==BST_CHECKED ? -1 : t.wHour*60+t.wMinute};
                s->finished=true;
            }
            if(id==102) { s->result={true,L"",-1}; s->finished=true; }
            if(id==IDCANCEL) s->finished=true;
            return 0;
        }
        if(msg==WM_CLOSE) { s->finished=true; return 0; }
        return DefWindowProcW(h,msg,wp,lp);
    }
    inline Result Show(HWND owner,const std::wstring& date,int minute) {
        INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_DATE_CLASSES}; InitCommonControlsEx(&ic);
        static const wchar_t* name=L"Pogget.Board.SchedulePicker";
        WNDCLASSW wc{}; wc.hInstance=GetModuleHandleW(nullptr); wc.lpszClassName=name;
        wc.lpfnWndProc=Proc; wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);
        RegisterClassW(&wc);
        State s; s.result.date=date; s.result.minute=minute;
        RECT r{}; GetWindowRect(owner,&r);
        MONITORINFO mi{sizeof(mi)}; GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi);
        const UINT dpi=GetDpiForWindow(owner); const float scale=(dpi?dpi:96)/96.0f;
        auto px=[&](int n){return (int)(n*scale);};
        const int width=px(340),height=px(392);
        const int x=std::clamp<int>(r.left+(r.right-r.left-width)/2,mi.rcWork.left,(std::max<int>)(mi.rcWork.left,mi.rcWork.right-width));
        const int y=std::clamp<int>(r.top+40,mi.rcWork.top,(std::max<int>)(mi.rcWork.top,mi.rcWork.bottom-height));
        HWND h=CreateWindowExW(WS_EX_DLGMODALFRAME|WS_EX_TOOLWINDOW,name,L"安排截止日期",
            WS_POPUP|WS_CAPTION|WS_SYSMENU,x,y,width,height,owner,nullptr,wc.hInstance,&s);
        if(!h) return {};
        s.font=CreateFontW(-px(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
        auto control=[&](const wchar_t* type,const wchar_t* text,DWORD style,int id,int cx,int cy,int w,int ht) {
            HWND c=CreateWindowExW(0,type,text,WS_CHILD|WS_VISIBLE|style,px(cx),px(cy),px(w),px(ht),h,(HMENU)(INT_PTR)id,wc.hInstance,nullptr);
            SendMessageW(c,WM_SETFONT,(WPARAM)s.font,TRUE); return c;
        };
        s.calendar=control(MONTHCAL_CLASSW,L"",MCS_NOTODAYCIRCLE|WS_TABSTOP,100,18,12,300,225);
        SYSTEMTIME d{},bounds[2]{}; GetLocalTime(&d);
        bounds[0].wYear=1970; bounds[0].wMonth=1; bounds[0].wDay=1;
        bounds[1].wYear=2099; bounds[1].wMonth=12; bounds[1].wDay=31;
        MonthCal_SetRange(s.calendar,GDTR_MIN|GDTR_MAX,bounds);
        if(BoardSchedule::IsDate(date)) { d.wYear=(WORD)std::stoi(date.substr(0,4));d.wMonth=(WORD)std::stoi(date.substr(5,2));d.wDay=(WORD)std::stoi(date.substr(8,2)); }
        MonthCal_SetCurSel(s.calendar,&d);
        s.allDay=control(L"BUTTON",L"全天（不指定时刻）",BS_AUTOCHECKBOX|WS_TABSTOP,101,22,248,174,28);
        SendMessageW(s.allDay,BM_SETCHECK,minute<0?BST_CHECKED:BST_UNCHECKED,0);
        s.time=control(DATETIMEPICK_CLASSW,L"",DTS_TIMEFORMAT|DTS_UPDOWN|WS_TABSTOP,103,209,248,101,28);
        SendMessageW(s.time,DTM_SETFORMATW,0,(LPARAM)L"HH:mm");
        d.wHour=minute<0?18:minute/60; d.wMinute=minute<0?0:minute%60;
        DateTime_SetSystemtime(s.time,GDT_VALID,&d); EnableWindow(s.time,minute>=0);
        control(L"BUTTON",L"未安排",BS_PUSHBUTTON|WS_TABSTOP,102,22,300,82,32);
        control(L"BUTTON",L"取消",BS_PUSHBUTTON|WS_TABSTOP,IDCANCEL,128,300,82,32);
        control(L"BUTTON",L"确定",BS_DEFPUSHBUTTON|WS_TABSTOP,IDOK,228,300,82,32);
        EnableWindow(owner,FALSE); ShowWindow(h,SW_SHOW); SetForegroundWindow(h); SetFocus(s.calendar);
        MSG m{}; bool quit=false;
        while(!s.finished) {
            const int got=GetMessageW(&m,nullptr,0,0);
            if(got<=0) { quit=(got==0); break; }
            if(m.message==WM_KEYDOWN && m.wParam==VK_ESCAPE) { s.finished=true; break; }
            if(!IsDialogMessageW(h,&m)) { TranslateMessage(&m); DispatchMessageW(&m); }
        }
        EnableWindow(owner,TRUE); DestroyWindow(h); DeleteObject(s.font); SetForegroundWindow(owner);
        if(quit) PostQuitMessage((int)m.wParam);
        return s.result;
    }
}
