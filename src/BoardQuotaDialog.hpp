// BoardQuotaDialog.hpp - 额度提醒编辑弹窗（原生 Win32，与 BoardDatePicker 同构）
#pragma once

#include "BoardPch.hpp"
#include "BoardModel.hpp"
#include "BoardQuota.hpp"

#include <CommCtrl.h>
#include <algorithm>
#include <ctime>
#include <string>
#include <vector>

namespace BoardQuotaDialog {

    struct Draft {
        std::wstring id;
        std::wstring name;
        int64_t nextReset = 0;   // 编辑中的「下次重置时刻」
        int periodDays = 7;
        bool enabled = true;
    };

    struct State {
        std::vector<Draft> drafts;
        int current = -1;
        bool accepted = false;
        bool finished = false;
        bool syncing = false;

        HWND list = nullptr;
        HWND btnAdd = nullptr, btnDel = nullptr, btnUp = nullptr, btnDown = nullptr;
        HWND editName = nullptr;
        HWND pickDate = nullptr, pickTime = nullptr;
        HWND editPeriod = nullptr, spinPeriod = nullptr;
        HWND chkEnabled = nullptr;
        HWND btnFromNow = nullptr;
        HFONT font = nullptr;
    };

    inline SYSTEMTIME UnixToLocalSysTime(int64_t u) {
        std::tm t{};
        const time_t tt = (time_t)u;
        localtime_s(&t, &tt);
        SYSTEMTIME st{};
        st.wYear = (WORD)(t.tm_year + 1900);
        st.wMonth = (WORD)(t.tm_mon + 1);
        st.wDay = (WORD)t.tm_mday;
        st.wHour = (WORD)t.tm_hour;
        st.wMinute = (WORD)t.tm_min;
        st.wSecond = 0;
        return st;
    }

    inline int64_t LocalSysTimeToUnix(const SYSTEMTIME& d, const SYSTEMTIME& tmPart) {
        std::tm t{};
        t.tm_year = d.wYear - 1900;
        t.tm_mon = d.wMonth - 1;
        t.tm_mday = d.wDay;
        t.tm_hour = tmPart.wHour;
        t.tm_min = tmPart.wMinute;
        t.tm_sec = 0;
        t.tm_isdst = -1;
        __time64_t r = _mktime64(&t);
        return r > 0 ? (int64_t)r : BoardModel::NowUnix();
    }

    inline void PullRightToDraft(State* s) {
        if (!s || s->syncing || s->current < 0 || s->current >= (int)s->drafts.size()) return;
        auto& d = s->drafts[s->current];
        wchar_t nameBuf[64]{};
        GetWindowTextW(s->editName, nameBuf, 64);
        d.name = BoardModel::NormalizeText(nameBuf);
        if (d.name.empty()) d.name = L"未命名";
        if (d.name.size() > 16) d.name.resize(16);

        wchar_t pBuf[16]{};
        GetWindowTextW(s->editPeriod, pBuf, 16);
        const int pd = _wtoi(pBuf);
        d.periodDays = std::clamp(pd > 0 ? pd : 7, 1, 60);

        SYSTEMTIME sd{}, st{};
        DateTime_GetSystemtime(s->pickDate, &sd);
        DateTime_GetSystemtime(s->pickTime, &st);
        d.nextReset = LocalSysTimeToUnix(sd, st);
        d.enabled = (SendMessageW(s->chkEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED);
    }

    inline void RefreshList(State* s) {
        s->syncing = true;
        SendMessageW(s->list, LB_RESETCONTENT, 0, 0);
        for (const auto& d : s->drafts) {
            std::wstring label = d.enabled ? d.name : (d.name + L"（停用）");
            SendMessageW(s->list, LB_ADDSTRING, 0, (LPARAM)label.c_str());
        }
        if (s->current >= (int)s->drafts.size()) s->current = (int)s->drafts.size() - 1;
        if (s->current >= 0) SendMessageW(s->list, LB_SETCURSEL, s->current, 0);
        s->syncing = false;
    }

    inline void PushDraftToRight(State* s) {
        s->syncing = true;
        const bool has = (s->current >= 0 && s->current < (int)s->drafts.size());
        EnableWindow(s->editName, has);
        EnableWindow(s->pickDate, has);
        EnableWindow(s->pickTime, has);
        EnableWindow(s->editPeriod, has);
        EnableWindow(s->spinPeriod, has);
        EnableWindow(s->chkEnabled, has);
        EnableWindow(s->btnFromNow, has);
        EnableWindow(s->btnDel, has);
        EnableWindow(s->btnUp, has && s->current > 0);
        EnableWindow(s->btnDown, has && s->current + 1 < (int)s->drafts.size());
        EnableWindow(s->btnAdd, s->drafts.size() < 12);

        if (has) {
            const auto& d = s->drafts[s->current];
            SetWindowTextW(s->editName, d.name.c_str());
            SYSTEMTIME st = UnixToLocalSysTime(d.nextReset);
            DateTime_SetSystemtime(s->pickDate, GDT_VALID, &st);
            DateTime_SetSystemtime(s->pickTime, GDT_VALID, &st);
            SetWindowTextW(s->editPeriod, std::to_wstring(d.periodDays).c_str());
            SendMessageW(s->chkEnabled, BM_SETCHECK, d.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
        } else {
            SetWindowTextW(s->editName, L"");
            SetWindowTextW(s->editPeriod, L"7");
            SendMessageW(s->chkEnabled, BM_SETCHECK, BST_UNCHECKED, 0);
        }
        s->syncing = false;
    }

    inline LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        auto* s = reinterpret_cast<State*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            s = static_cast<State*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(s));
        }
        if (!s) return DefWindowProcW(h, msg, wp, lp);

        if (msg == WM_COMMAND) {
            const int id = LOWORD(wp);
            const int code = HIWORD(wp);

            if (id == 200 && code == LBN_SELCHANGE) {
                PullRightToDraft(s);
                const int sel = (int)SendMessageW(s->list, LB_GETCURSEL, 0, 0);
                s->current = sel;
                PushDraftToRight(s);
                return 0;
            }
            if (id == 201) { // 新增
                if (s->drafts.size() >= 12) return 0;
                PullRightToDraft(s);
                const int64_t now = BoardModel::NowUnix();
                Draft d;
                d.id = BoardModel::NewId(L"q");
                d.name = L"新模型";
                d.periodDays = 7;
                d.nextReset = now + 7LL * 86400;
                d.enabled = true;
                s->drafts.push_back(std::move(d));
                s->current = (int)s->drafts.size() - 1;
                RefreshList(s);
                PushDraftToRight(s);
                SetFocus(s->editName);
                SendMessageW(s->editName, EM_SETSEL, 0, -1);
                return 0;
            }
            if (id == 202) { // 删除
                if (s->current < 0 || s->current >= (int)s->drafts.size()) return 0;
                s->drafts.erase(s->drafts.begin() + s->current);
                if (s->current >= (int)s->drafts.size()) s->current = (int)s->drafts.size() - 1;
                RefreshList(s);
                PushDraftToRight(s);
                return 0;
            }
            if (id == 203 && s->current > 0) { // 上移
                PullRightToDraft(s);
                std::swap(s->drafts[s->current], s->drafts[s->current - 1]);
                --s->current;
                RefreshList(s);
                PushDraftToRight(s);
                return 0;
            }
            if (id == 204 && s->current >= 0 && s->current + 1 < (int)s->drafts.size()) { // 下移
                PullRightToDraft(s);
                std::swap(s->drafts[s->current], s->drafts[s->current + 1]);
                ++s->current;
                RefreshList(s);
                PushDraftToRight(s);
                return 0;
            }
            if (id == 215 && s->current >= 0 && s->current < (int)s->drafts.size()) { // 从现在开始计时
                PullRightToDraft(s);
                auto& d = s->drafts[s->current];
                d.nextReset = BoardModel::NowUnix() + (int64_t)std::clamp(d.periodDays, 1, 60) * 86400;
                PushDraftToRight(s);
                return 0;
            }
            if (id == 210 && code == EN_CHANGE && !s->syncing && s->current >= 0) {
                PullRightToDraft(s);
                RefreshList(s);
                return 0;
            }
            if (id == 214 && !s->syncing && s->current >= 0) {
                PullRightToDraft(s);
                RefreshList(s);
                return 0;
            }
            if (id == IDOK) {
                PullRightToDraft(s);
                s->accepted = true;
                s->finished = true;
                return 0;
            }
            if (id == IDCANCEL) {
                s->finished = true;
                return 0;
            }
        }
        if (msg == WM_CLOSE) { s->finished = true; return 0; }
        return DefWindowProcW(h, msg, wp, lp);
    }

    inline bool Show(HWND owner, std::vector<BoardQuota::Timer>& items, int selectIndex) {
        INITCOMMONCONTROLSEX ic{ sizeof(ic), ICC_DATE_CLASSES | ICC_UPDOWN_CLASS };
        InitCommonControlsEx(&ic);

        static const wchar_t* kCls = L"Pogget.Board.QuotaEditor";
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kCls;
        wc.lpfnWndProc = Proc;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        RegisterClassW(&wc);

        State s;
        const int64_t now = BoardModel::NowUnix();
        for (const auto& q : items) {
            Draft d;
            d.id = q.id.empty() ? BoardModel::NewId(L"q") : q.id;
            d.name = q.name;
            d.periodDays = std::clamp(q.periodDays, 1, 60);
            d.nextReset = BoardQuota::NextReset(q, now);
            d.enabled = q.enabled;
            s.drafts.push_back(std::move(d));
        }
        if (selectIndex < 0 && s.drafts.size() < 12) {
            Draft d;
            d.id = BoardModel::NewId(L"q");
            d.name = L"新模型";
            d.periodDays = 7;
            d.nextReset = now + 7LL * 86400;
            d.enabled = true;
            s.drafts.push_back(std::move(d));
            s.current = (int)s.drafts.size() - 1;
        } else if (selectIndex >= 0 && selectIndex < (int)s.drafts.size()) {
            s.current = selectIndex;
        } else if (!s.drafts.empty()) {
            s.current = 0;
        }

        RECT r{}; GetWindowRect(owner, &r);
        MONITORINFO mi{ sizeof(mi) };
        GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
        const UINT dpi = GetDpiForWindow(owner);
        const float sc = (dpi ? dpi : 96) / 96.0f;
        auto px = [&](int n) { return (int)(n * sc); };

        const int W = px(520), H = px(340);
        const int x = std::clamp<int>(r.left + (r.right - r.left - W) / 2,
                                      mi.rcWork.left, (std::max<int>)(mi.rcWork.left, mi.rcWork.right - W));
        const int y = std::clamp<int>(r.top + 40,
                                      mi.rcWork.top, (std::max<int>)(mi.rcWork.top, mi.rcWork.bottom - H));

        HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOOLWINDOW, kCls, L"额度提醒",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, W, H,
                                 owner, nullptr, wc.hInstance, &s);
        if (!h) return false;

        s.font = CreateFontW(-px(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
        auto ctl = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id,
                       int cx, int cy, int w, int ht, DWORD ex = 0) {
            HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style,
                                     px(cx), px(cy), px(w), px(ht), h, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
            SendMessageW(c, WM_SETFONT, (WPARAM)s.font, TRUE);
            return c;
        };

        // 左侧列表 + 操作按钮
        s.list    = ctl(L"LISTBOX", L"", LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP | WS_BORDER, 200, 14, 14, 170, 218);
        s.btnAdd  = ctl(L"BUTTON", L"新增", BS_PUSHBUTTON | WS_TABSTOP, 201, 14, 240, 40, 28);
        s.btnDel  = ctl(L"BUTTON", L"删除", BS_PUSHBUTTON | WS_TABSTOP, 202, 58, 240, 40, 28);
        s.btnUp   = ctl(L"BUTTON", L"↑",   BS_PUSHBUTTON | WS_TABSTOP, 203, 102, 240, 38, 28);
        s.btnDown = ctl(L"BUTTON", L"↓",   BS_PUSHBUTTON | WS_TABSTOP, 204, 144, 240, 40, 28);

        // 右侧编辑表单
        ctl(L"STATIC", L"名称：", 0, 0, 200, 18, 70, 20);
        s.editName = ctl(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | WS_BORDER, 210, 200, 40, 290, 26);
        SendMessageW(s.editName, EM_LIMITTEXT, 16, 0);

        ctl(L"STATIC", L"下次重置时间：", 0, 0, 200, 76, 120, 20);
        s.pickDate = ctl(DATETIMEPICK_CLASSW, L"", DTS_SHORTDATECENTURYFORMAT | WS_TABSTOP, 211, 200, 98, 165, 28);
        SendMessageW(s.pickDate, DTM_SETFORMATW, 0, (LPARAM)L"yyyy-MM-dd");
        s.pickTime = ctl(DATETIMEPICK_CLASSW, L"", DTS_TIMEFORMAT | DTS_UPDOWN | WS_TABSTOP, 212, 375, 98, 115, 28);
        SendMessageW(s.pickTime, DTM_SETFORMATW, 0, (LPARAM)L"HH:mm");

        ctl(L"STATIC", L"周期（天，1~60）：", 0, 0, 200, 138, 135, 20);
        s.editPeriod = ctl(L"EDIT", L"7", ES_NUMBER | WS_TABSTOP | WS_BORDER, 213, 340, 134, 62, 26);
        s.spinPeriod = CreateWindowExW(0, UPDOWN_CLASSW, L"",
                                       WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS,
                                       0, 0, 0, 0, h, (HMENU)216, wc.hInstance, nullptr);
        SendMessageW(s.spinPeriod, UDM_SETBUDDY, (WPARAM)s.editPeriod, 0);
        SendMessageW(s.spinPeriod, UDM_SETRANGE32, 1, 60);

        s.chkEnabled = ctl(L"BUTTON", L"启用该提醒", BS_AUTOCHECKBOX | WS_TABSTOP, 214, 200, 174, 120, 24);
        s.btnFromNow = ctl(L"BUTTON", L"从现在开始计时", BS_PUSHBUTTON | WS_TABSTOP, 215, 200, 208, 136, 30);

        // 底部确定 / 取消
        ctl(L"BUTTON", L"取消", BS_PUSHBUTTON | WS_TABSTOP, IDCANCEL, 326, 260, 76, 32);
        ctl(L"BUTTON", L"确定", BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK, 414, 260, 76, 32);

        RefreshList(&s);
        PushDraftToRight(&s);

        EnableWindow(owner, FALSE);
        ShowWindow(h, SW_SHOW);
        SetForegroundWindow(h);
        SetFocus(selectIndex < 0 ? s.editName : s.list);
        if (selectIndex < 0) SendMessageW(s.editName, EM_SETSEL, 0, -1);

        MSG m{}; bool quit = false;
        while (!s.finished) {
            const int got = GetMessageW(&m, nullptr, 0, 0);
            if (got <= 0) { quit = (got == 0); break; }
            if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { s.finished = true; break; }
            if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
        }

        EnableWindow(owner, TRUE);
        DestroyWindow(h);
        DeleteObject(s.font);
        SetForegroundWindow(owner);
        if (quit) PostQuitMessage((int)m.wParam);

        if (!s.accepted) return false;
        items.clear();
        for (const auto& d : s.drafts) {
            BoardQuota::Timer q;
            q.id = d.id;
            q.name = d.name.empty() ? L"未命名" : d.name;
            q.periodDays = std::clamp(d.periodDays, 1, 60);
            q.anchor = BoardQuota::AnchorFromNextReset(d.nextReset, q.periodDays);
            q.enabled = d.enabled;
            items.push_back(std::move(q));
        }
        return true;
    }

} // namespace BoardQuotaDialog
