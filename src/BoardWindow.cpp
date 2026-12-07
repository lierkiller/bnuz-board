#include "BoardPch.hpp"
// BoardWindow.cpp - 主窗口实现
//
// 窗口结构（自上而下）：
//   ┌──────────────────────────────────────────┐
//   │ ● BNUZ公告待办          ◆  ▣  ✕      │  38px 标题条 #898989
//   ├────────────────────┬─────────────────────┤
//   │      公告 20       │        待办         │  44px 横向页签
//   │       ▔▔▔▔         │                     │  （强调色下划线）
//   ├────────────────────┴─────────────────────┤
//   │  卡片列表 …                              │  内容区 #313131
//   └──────────────────────────────────────────┘
//
// 页签为什么不用本体的 VinaSideTab：那套侧边页签是给大窗口设计的（图标 + 竖排），
// 在窄窗里会把标题和内容挤到重叠。横向页签在窄窗下更稳。
#include "BoardWindow.hpp"
#include "Theme.hpp"
#include "BoardModel.hpp"
#include "AnnounceFeed.hpp"
#include "BoardText.hpp"
#include "BoardQuotaDialog.hpp"
#include "DesktopLayer.hpp"
#include "LegacyUtils.hpp"

#include <shellapi.h>

#include <algorithm>

using namespace BoardTheme;

// ---------------------------------------------------------------- 透明热区控件

namespace BoardWindowCtl {

    // ClickCatcher - 完全透明的事件热区
    //
    // 为什么不用 VinaButton 当"隐形按钮"：VinaButton::CreateCtl 会无脑画一整套
    // 卡片外观（圆角填充 + 描边 + 悬浮遮罩 + 阴影），不管传什么颜色都会盖住
    // 底下我们自己画的 chrome（实测：页签条被三个灰框盖掉）。
    // 所以这里用一个只做命中、不做任何绘制的控件。
    class ClickCatcher : public VertexUIControl {
    public:
        void Set(int x, int y, int cx, int cy, std::function<void()> onClick) {
            this->x = x; this->y = y; this->cx = cx; this->cy = cy;
            onClick_ = std::move(onClick);
        }

        virtual void CreateCtl(HWND, HRT) {}   // 什么都不画

        virtual int AddEvent(const vinaPoint& pt, vinaEvent ev) {
            const bool inside = (pt.x >= x && pt.x < x + cx && pt.y >= y && pt.y < y + cy);
            if (ev == vinaEvent::mouseOver) {
                if (IsHoverd != inside) {
                    IsHoverd = inside;
                    if (hWnd_) Refresh(hWnd_);
                }
                return 0;
            }
            if (ev != vinaEvent::mouseUp) return 0;
            if (inside && onClick_) onClick_();
            return 0;
        }

        virtual void CreateInheritedCtl(HWND hWnd, HRT hdc, std::shared_ptr<ClickCatcher> vuic) {
            hWnd_ = hWnd;
            (void)hdc; (void)vuic;
        }

        virtual VertexUIPos GetCurrentRect() {
            VertexUIPos p{ x, y, cx, cy };
            return p;
        }

        bool Hovered() const { return IsHoverd; }

    private:
        std::function<void()> onClick_;
        HWND hWnd_ = nullptr;
    };

} // namespace BoardWindowCtl

using BoardWindowCtl::ClickCatcher;

// ---------------------------------------------------------------- 常量与工具

namespace {

    constexpr const wchar_t* kWindowClass = L"Pogget.Vina.Board.Class";
    constexpr const wchar_t* kWindowTitle = L"BNUZ公告待办";

    constexpr int kTitleH  = kTitleBarH; // 44px M3 标题条
    constexpr int kTabsH   = 44;         // 横向胶囊页签条

    // 托盘右键菜单的命令 ID。
    // 用 TrackPopupMenu(TPM_RETURNCMD) 直接拿返回值，不走 WM_COMMAND，
    // 免得跟 VinaUI 自己的消息分发打架。
    constexpr UINT kCmdToggleVisible = 40001;
    constexpr UINT kCmdAutoStart     = 40002;
    constexpr UINT kCmdOpenDataDir   = 40003;
    constexpr UINT kCmdQuit          = 40004;
    constexpr UINT kCmdEdgeHide      = 40005;

    // 记住的位置还"够得着"吗？
    //
    // 判定标准不是"整个窗口都在屏幕里"，而是"至少有 120x40 露在某个显示器的
    // 工作区里" —— 够用户看见并抓住它拖回来就行。这样：
    //   * 双屏用户把窗口放到副屏 -> 不会被拽回主屏（早期版本硬夹主屏工作区，副屏直接失效）
    //   * 故意把窗口拖出去一点点 -> 重启还在原地（之前会被夹回来，用户会以为位置没记住）
    //   * 换了分辨率 / 拔了副屏 -> 完全够不着，这时才退回默认位置
    bool PosReachable(int x, int y, int w, int h) {
        RECT rc{ x, y, x + w, y + h };
        HMONITOR mon = MonitorFromRect(&rc, MONITOR_DEFAULTTONULL);
        if (!mon) return false;
        MONITORINFO mi{};
        mi.cbSize = sizeof(MONITORINFO);
        if (!GetMonitorInfoW(mon, &mi)) return false;
        RECT in{};
        if (!IntersectRect(&in, &rc, &mi.rcWork)) return false;
        return (in.right - in.left) >= 120 && (in.bottom - in.top) >= 40;
    }

    void DrawBoardTitle(HRT rt, float x, float y, float maxWidth, COLORREF accent) {
        const COLORREF dotBg = (accent == kPrimary) ? kPrimary : accent;
        D2DDrawRoundRect(rt, x, y + 1.0f, 20, 20, dotBg, 10, 1);
        D2DDrawRoundRect(rt, x + 5.5f, y + 7.5f, 9, 2, kSurface, 1, 0.95f);
        D2DDrawRoundRect(rt, x + 5.5f, y + 12.5f, 6, 2, kSurface, 1, 0.95f);
        BoardText::Draw(rt, kWindowTitle, x + 28, y + 1, maxWidth - 28, 15,
                        kOnSurface, 1, DWRITE_FONT_WEIGHT_MEDIUM);
    }

    // 标题栏图标的透明热区。
    // 符号本身在 chrome 阶段已经用 BoardText::Draw 画过了，这里只挂命中区。
    void AttachIconHotspot(std::shared_ptr<ClickCatcher>& btn, D2DVertexUIPanel* panel,
                           float x, float y, float sz, std::function<void()> onClick) {
        if (!btn) btn = std::make_shared<ClickCatcher>();
        btn->Set((int)(x - 6), (int)(y - 6), (int)sz + 12, (int)sz + 12, std::move(onClick));
        panel->Add(btn);
    }

} // namespace

// ---------------------------------------------------------------- 生命周期

BoardWindow::BoardWindow() {
    win_ = new VinaWindow();
    s_instance_ = this;   // 窗口过程是静态函数，需要它找回实例
}

BoardWindow::~BoardWindow() {
    StopDockAnimationClock();
    win_ = nullptr;
}

bool BoardWindow::OpenExternal(const std::wstring& url) {
    if (url.empty()) return false;
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

bool BoardWindow::IsAutoStartOn() const {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
            0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;
    wchar_t buf[1024]{};
    DWORD sz = sizeof(buf), type = 0;
    const LSTATUS st = RegQueryValueExW(hKey, L"PoggetBoard", nullptr, &type, (LPBYTE)buf, &sz);
    RegCloseKey(hKey);
    return st == ERROR_SUCCESS;
}

void BoardWindow::ApplyAutoStart(bool on) {
    wchar_t isolated[32768]{};
    if(GetEnvironmentVariableW(L"POGGET_BOARD_DATA_DIR",isolated,32768))return;
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
            0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
        return;
    if (on) {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        const std::wstring quoted = L"\"" + std::wstring(path) + L"\"";
        RegSetValueExW(hKey, L"PoggetBoard", 0, REG_SZ,
            (const BYTE*)quoted.c_str(), (DWORD)((quoted.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(hKey, L"PoggetBoard");
    }
    RegCloseKey(hKey);
}

void BoardWindow::ShowTrayMenu() {
    if (!win_ || !win_->GetHandle()) return;
    HWND h = win_->GetHandle();

    const bool autoOn = IsAutoStartOn();
    HMENU m = CreatePopupMenu();
    if (!m) return;

    AppendMenuW(m, MF_STRING, kCmdToggleVisible, visible_ && !collapsed_ ? L"隐藏看板" : L"显示看板");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (autoOn ? MF_CHECKED : 0u), kCmdAutoStart, L"开机自动启动");
    AppendMenuW(m,MF_STRING|(store_->Settings().edgeHide?MF_CHECKED:0u),kCmdEdgeHide,L"贴边自动隐藏");
    AppendMenuW(m, MF_STRING, kCmdOpenDataDir, L"打开数据文件夹");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, kCmdQuit, L"退出 BNUZ公告待办");

    // 托盘菜单有个经典坑：不先把窗口设成前台，菜单**点别处不会消失**，
    // 会一直挂在屏幕上。SetForegroundWindow + 事后补一条 WM_NULL 是官方推荐的解法。
    SetForegroundWindow(h);
    POINT pt{};
    GetCursorPos(&pt);
    menuOpen_=true;
    const UINT cmd = (UINT)TrackPopupMenu(
        m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, h, nullptr);
    menuOpen_=false;
    DestroyMenu(m);
    PostMessageW(h, WM_NULL, 0, 0);

    switch (cmd) {
    case kCmdEdgeHide:
        SetDockCollapsed(false,false);
        store_->Settings().edgeHide=!store_->Settings().edgeHide;
        store_->SaveSettings();
        SnapDock();
        break;
    case kCmdToggleVisible:
        ToggleVisible();
        break;

    case kCmdAutoStart: {
        auto& s = store_->Settings();
        s.autoStart = !s.autoStart;
        store_->SaveSettings();
        ApplyAutoStart(s.autoStart);
        break;
    }

    case kCmdOpenDataDir: {
        const std::wstring dir = store_->Dir();
        if (!dir.empty())
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        break;
    }

    case kCmdQuit:
        PostMessageW(h,WM_CLOSE,0,0);
        break;

    default:
        break;
    }
}

bool BoardWindow::ShouldFetchNow() const {
    if (!store_) return false;
    const int64_t now = BoardModel::NowUnix();
    const int64_t interval = (int64_t)store_->Settings().refreshSec;
    const int64_t last = (std::max)(store_->Data().lastFetchTry, store_->Data().lastFetchOk);
    if (last <= 0) return true;
    return (now - last) >= interval;
}

// ---------------------------------------------------------------- 初始化

bool BoardWindow::Init(BoardStore* store, HINSTANCE hInst) {
    (void)hInst;
    store_ = store;
    if (!store_) return false;

    const auto cfg = store_->Settings();   // 拷一份，避免后面引用失效

    unsigned long accent = BoardModel::ParseHexColor(cfg.accent, kAccent);
    if (accent == 0) accent = kAccent;

    announce_.SetStore(store_);
    announce_.SetAccent(accent);
    announce_.onOpenUrl = [](const std::wstring& url) { return OpenExternal(url); };

    todo_.SetStore(store_);
    todo_.SetAccent(accent);

    // 把打字接口交给窗口过程（桌面层窗口拿不到键盘消息，必须自己转发）
    {
        TypingHost host;
        host.hit    = [this](int x, int y) { return activeTab_==1 && !collapsed_ && !dockAnimating_ && todo_.InputHit(x, y); };
        host.begin  = [this](int, int) { todo_.BeginTyping(); };
        host.key    = [this](unsigned long vk) { return todo_.HandleKey(vk); };
        host.chr    = [this](wchar_t ch) { return todo_.HandleChar(ch); };
        host.typing = [this]() { return todo_.IsTyping(); };
        SetTypingHost(std::move(host));
    }

    activeTab_ = cfg.lastTab;

    // Explorer 重启会广播 TaskbarCreated；收到就重新应用窗口层次
    explorerRestartMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

    // ---- 窗口几何 ----
    const int w = (int)(cfg.windowW * gScale);
    const int h = (int)(cfg.windowH * gScale);
    int x = cfg.windowX, y = cfg.windowY;

    // 默认位置：主屏右上角，留出边距
    auto defaultPos = [&](int& ox, int& oy) {
        RECT wa{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        ox = wa.right - w - (int)(24 * gScale);
        oy = wa.top + (int)(48 * gScale);
    };

    if (x == -1 && y == -1) {
        defaultPos(x, y);            // 首次启动
    } else if (!PosReachable(x, y, w, h)) {
        // 记住的位置已经不在任何显示器上了（换过分辨率 / 拔了副屏 / 拖太远）。
        // 这时候退回默认位置，而不是"硬夹回主屏" —— 见 PosReachable 的注释。
        defaultPos(x, y);
    }

    win_->Set(x, y, w, h, kWindowClass, kWindowTitle);
    win_->SetOutFrame(VinaWindow::Client);
    win_->SetRoundRgn((int)(kCornerRad * gScale));
    // 置顶与否交给 DesktopLayer 决定（见 OnCreateCmd）：VinaUI 自己的 SetTopMost
    // 只在 WM_WINDOWPOSCHANGING 里改 hwndInsertAfter，窗口创建后不 SetWindowPos
    // 就永远不会真正生效 —— 表现就是"看着在最上面，实际被别的窗口盖住"。
    win_->SetShowFlag(true);


    // 注意：这里**不能**开 VinaWindow::SetActivateFloat。
    // 那个开关的语义是"临时浮层"——失焦就 PostQuitMessage 把自己关掉。
    // 桌面层窗口本来就不抢焦点，一开这个，点一下别的窗口它就自杀了。
    win_->CreatePanel([this](HWND hWnd, ID2D1HwndRenderTarget* hrt) {
        PaintMain(hWnd, hrt);
    });

    win_->OnCreateCmd = [this]() {
        // 界面动画仅在交互时运行；公告维护不再依赖每帧重绘。

        // 消息接管（见 InstallMessageHook 的注释：为什么不能用 VinaUI 的 SetExtraMsg）
        InstallMessageHook();
        SetTimer(hwnd_,kMaintenanceTimerId,1000,nullptr);

        // 托盘图标：左键呼出/收起，右键弹菜单
        // （开机自启、打开数据文件夹、退出都在菜单里 —— 见 ShowTrayMenu）
        win_->InitTrayIcon(
            [this]() { ToggleVisible(); },
            [this]() { ShowTrayMenu(); });

        // 应用窗口层次（桌面层 / 置顶浮层）
        SyncFullscreenSuppression();
        ApplyLayerMode();

        // 开机自启：让注册表和设置保持一致。
        //   * 设置开着 -> 每次都重写一遍 Run 项（顺便修正 exe 被挪走后的旧路径）
        //   * 设置关着、注册表里却还残留着我们的项 -> 清掉（比如手改过配置文件）
        // 不这么同步的话，这个开关就只是配置文件里一个没人理会的字段 ——
        // 之前 ApplyAutoStart / IsAutoStartOn 写好了却从来没被调用过。
        if (store_->Settings().autoStart) ApplyAutoStart(true);
        else if (IsAutoStartOn())         ApplyAutoStart(false);

        // 自启遵循保存的层级，不在其他程序或游戏上方自动亮相。

        // 首次抓取放在窗口显示之后，避免启动白屏
        wchar_t offline[8]{};
        if(!GetEnvironmentVariableW(L"POGGET_BOARD_OFFLINE",offline,8))newBadge_ = announce_.RefreshNow(false);
        firstFetchDone_ = true;
        SnapDock();
        if (win_ && win_->GetHandle()) Refresh(win_->GetHandle());
    };

    return true;
}

int BoardWindow::Run() {
    return win_->RunFull();
}

void BoardWindow::InstallMessageHook() {
    if (!win_ || !win_->GetHandle()) return;
    hwnd_ = win_->GetHandle();
    if (hooked_) return;

    // 为什么用 SetWindowLongPtr 子类化，而不是 VinaUI 的 VinaWindow::SetExtraMsg：
    // 实测本机（MSVC 19.51 + 这份 VinaUI）上 SetExtraMsg 注册的回调**从来不会被调用** ——
    // 发 WM_APP+1 时 VinaUI 的 switch 落到 default，但 extrafunc 那个分支没执行
    //（钩子里的"无条件写文件"也没触发）。子类化是标准 Win32 手段，没有这个坑。
    //
    // 原始窗口过程存成静态变量：这个程序同时只会有一个 BoardWindow。
    prevWndProc_ = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(hwnd_, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(&BoardWindow::HookedWndProc)));
    hooked_ = (prevWndProc_ != nullptr);

    // 子类化是"窗口创建之后"才装上的，而 WM_NCCALCSIZE 在创建时就发过一次了。
    // 这里补一次 SWP_FRAMECHANGED，逼系统按新的 NCCALCSIZE 重算客户区
    // （否则那 1px 非客户区白线要等窗口尺寸变化才会消失）。
    if (hooked_) {
        // ★ 必须把尺寸边框样式一起摘掉，不然会换成一圈更粗的白框。
        //
        // VinaUI 建窗口用的是普通重叠窗口样式。客户区铺满之后，"尺寸边框"就整个
        // 落在客户区最外圈了 —— 它的宽度是 SM_CXSIZEFRAME + SM_CXPADDEDBORDER
        // = 4 + 4 = **8px**，于是四边各出现一圈 8px 浅灰框（用户看到的"白框"）。
        // 默认 NCCALCSIZE 时没这么明显，是因为系统把那圈切成了非客户区、
        // 只在顶部漏了 1px 出来。
        //
        // 摘掉 WS_CAPTION / WS_THICKFRAME 后窗口彻底无边框，系统不再画任何东西。
        // 拖动和缩放本来就不靠系统边框（标题栏拖动是自绘的），所以没有副作用；
        // WS_SYSMENU 保留，Alt+F4 仍然能关。
        LONG_PTR st = GetWindowLongPtrW(hwnd_, GWL_STYLE);
        st &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
        SetWindowLongPtrW(hwnd_, GWL_STYLE, st);

        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

LRESULT CALLBACK BoardWindow::HookedWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    BoardWindow* self = s_instance_;
    if (!self || !self->prevWndProc_) return DefWindowProcW(h, msg, wp, lp);
    return self->HandleHookedMessage(h,msg,wp,lp);
}

LRESULT BoardWindow::HandleHookedMessage(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if(msg==kMsgDockFrame) {dockFramePending_=false;TickDockAnimation();return 0;}
    if(msg==kMsgPickSchedule) {todo_.OpenPendingSchedule();return 0;}
    if(msg==kMsgEditQuota) {OpenPendingQuotaEdit();return 0;}
    if(msg==WM_NCHITTEST && (collapsed_ || dockAnimating_))return HTCLIENT;
    if(msg==WM_TIMER && wp==kMaintenanceTimerId) { TickMaintenance();return 0; }
    if(msg==WM_TIMER && wp==kDockTimerId) { TickDock();return 0; }
    if(msg==WM_TIMER && wp==kDockAnimationTimerId) {TickDockAnimation();return 0;}
    if(msg==WM_TIMER && wp==kQuotaPulseTimerId) {
        if(visible_ && !collapsed_ && !dockAnimating_ && !fullscreenSuppressed_) InvalidateRect(h,nullptr,FALSE);
        else SyncQuotaPulse();
        return 0;
    }
    if((msg==WM_MOUSEMOVE || msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP || msg==WM_MOUSEWHEEL)
        && SyncFullscreenSuppression())return 0;
    if(msg==WM_LBUTTONUP && dockSuppressClick_){dockSuppressClick_=false;return 0;}
    if(msg==WM_TIMER && (wp==11 || wp==12) && (!visible_ || collapsed_ || dockAnimating_))return 0;
    if(msg==WM_MOUSEMOVE && dockAnimating_) {TickDock();return 0;}
    if(dockAnimating_ && (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP || msg==WM_MOUSEWHEEL)) {
        if(msg==WM_LBUTTONDOWN){dockSuppressClick_=true;if(collapsed_)SetDockCollapsed(false);}
        return 0;
    }
    if(msg==WM_MOUSEMOVE && !collapsed_) {
        SetTimer(h,11,33,nullptr);
    }
    if(msg==WM_MOUSEMOVE && collapsed_) { TickDock();return 0; }
    if(msg==WM_LBUTTONDOWN && collapsed_) {dockSuppressClick_=true;SetDockCollapsed(false);return 0;}
    if(msg==WM_LBUTTONDOWN)dockSuppressClick_=false;
    if(msg==WM_KILLFOCUS && !todo_.IsModal() && !menuOpen_) {
        if(typing_.key)typing_.key(VK_ESCAPE);
        EndTyping();
    }
    if(msg==WM_CLOSE) {
        SaveExpandedPosition();
        StopDockAnimationClock();
        KillTimer(h, kQuotaPulseTimerId); pulseRunning_ = false;
        DestroyWindow(h);PostQuitMessage(0);return 0;
    }
    // (0) 客户区铺满整个窗口 —— 干掉标题条上方那根 1px 白线。
    //
    // VinaUI 建窗口时用的是普通重叠窗口样式（带 WS_CAPTION / WS_BORDER /
    // WS_THICKFRAME / WS_SYSMENU），系统于是留了一条非客户区。实测本机上
    // 客户区原点比窗口矩形低 1px（GetClientRect 559 对 GetWindowRect 560），
    // 这 1px **不归 D2D 画**，由系统用主题色刷成浅灰 E3E3E3 —— 屏幕上就是
    // 标题条顶上那根白线。
    //
    // wParam 非 0 时返回 0 表示"客户区 = 整个窗口矩形"。窗口已经创建完了，
    // 所以还要补一次 SWP_FRAMECHANGED 让系统重算（见 ApplyOpacity 的调用点）。
    if (msg == WM_NCCALCSIZE && wp) return 0;

    // (0b) 又有人双击了图标：已有实例收到这条就临时浮到最前面亮相一下。
    //      单实例锁在 App.cpp，原因见那里的注释。
    if (msg == kMsgShowYourself) {
        BringToFront();
        return 0;
    }

    // (1) 桌面层模式下长期钉住 z 序：
    //     给 WINDOWPOS 加 SWP_NOZORDER，等于每次位置调整都告诉系统"别动我的层级"。
    if (msg == WM_WINDOWPOSCHANGING && BoardLayer::IsNoZOrderPinned(h)) {
        auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
        if (pos) pos->flags |= SWP_NOZORDER;
        // 不 return，继续交给原窗口过程处理移动/尺寸
    }

    // (2) 点窗口不要抢前台焦点 —— **但输入框例外**。
    //
    // 桌面层窗口平时不抢焦点（这样点它不会把当前程序切走）。可是打字必须要有键盘焦点：
    // Windows 只把 WM_CHAR/WM_KEYDOWN 发给**前台窗口**，桌面层窗口不是前台，
    // 所以输入框永远收不到字（踩过：待办"写不了东西"）。
    // 这里判断"这一下是否点在待办输入框上"，是就允许激活。
    if (msg == WM_MOUSEACTIVATE) {
        const bool desktopMode = (store_ && store_->Settings().desktopLayer);
        if (desktopMode) {
            // WM_MOUSEACTIVATE 的 lParam 是命中码／鼠标消息，并非屏幕坐标。
            POINT pt{};GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            if (typing_.hit && typing_.hit(pt.x, pt.y)) {
                ActivateForTyping();
                return MA_ACTIVATE;
            }
            return MA_NOACTIVATE;
        }
    }

    // (2b) 点输入框：即使 WM_MOUSEACTIVATE 因为各种原因没走到，这里也补一次激活，
    //      并且让输入框进入"正在输入"状态（画出光标）。
    if (msg == WM_LBUTTONDOWN && typing_.hit) {
        POINT pt{ (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
        if (typing_.hit(pt.x, pt.y)) {
            ActivateForTyping();
            if (typing_.begin) typing_.begin(pt.x, pt.y);
        }
    }

    // (2c) 键盘：Desktop 层下窗口拿不到键盘消息时，这两条就是唯一的输入通路。
    //      正常模式下 VinaEdit 自己会处理，这里**不抢**（避免重复输入）。
    if (msg == WM_KEYDOWN && typing_.key && typing_.typing && typing_.typing()) {
        const bool wasReturn = (wp == VK_RETURN);
        const bool wasEsc    = (wp == VK_ESCAPE);
        if (typing_.key((unsigned long)wp)) {
            if (wasReturn || wasEsc) EndTyping();
            return 0;
        }
    }
    if (msg == WM_CHAR && typing_.chr && typing_.typing && typing_.typing()) {
        if (typing_.chr((wchar_t)wp)) return 0;
    }

    // (4) 滚轮。
    //
    // VinaUI 原本的链路是：VinaWindow 收到 WM_MOUSEWHEEL → 把 -(HIWORD*0.15) 塞进
    // panel 的 instScrollDepth → 控件在 CreateCtl 里自己去读。这套有两个问题：
    //   1) instScrollDepth 是**共享**的，"谁先读谁消费"，读到的未必是该滚的那个列表；
    //   2) 那个值还带着方向，早先照抄成 `scroll_ -= delta` 方向正好反了 ——
    //      scroll_ 初值 0，一减成负数又被 clamp 回 0，于是**往下滚滚不动**。
    // 公告十几条、一屏只放得下 6 条时，表现就是"公告栏根本不能滚"。
    //
    // 这里改成按光标位置直接派发给当前页签的列表；光标不在列表上就放行，
    // 让 VinaUI 自己处理（例如 VinaEdit 的内部滚动）。
    // 坐标用**客户区物理坐标**，跟 UiTodoTab::InputHit 那是同一套（本机 gScale = 1）。
    if (msg == WM_MOUSEWHEEL) {
        POINT pt{ (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };   // WM_MOUSEWHEEL 给的是屏幕坐标
        ScreenToClient(h, &pt);
        const int notches = (int)(short)HIWORD(wp) / WHEEL_DELTA;     // 向上为正
        if (notches != 0) {
            // 按住 Ctrl 时滚轮改的是**窗口透明度**（一格 2%），不滚列表。
            // 取键盘状态而不是消息参数，因为滚轮消息的 wParam 低位在部分驱动上不可靠。
            if (GetKeyState(VK_CONTROL) & 0x8000) {
                NudgeOpacity(notches);
                return 0;
            }
            if (quota_.Wheel(pt.x, pt.y, notches)) {
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            const bool eaten = (activeTab_ == 0) ? announce_.Wheel(pt.x, pt.y, notches)
                                                 : todo_.Wheel(pt.x, pt.y, notches);
            if (eaten) {
                InvalidateRect(h, nullptr, FALSE);
                return 0;   // 吃掉，别让 panel 再拿到一份 depth
            }
        }
    }

    // (3) 标题栏拖动。
    //
    // 为什么不用 VinaUI 那套 ReleaseCapture + WM_NCLBUTTONDOWN/HTCAPTION：
    // 那个移动循环依赖"窗口能被激活"，而我们桌面层是 WS_EX_NOACTIVATE、
    // 点击时 WM_MOUSEACTIVATE 又返回 MA_NOACTIVATE —— 前台永远不切过来，
    // 移动循环就不会正常启动。所以自己实现：按下记坐标、移动算屏幕坐标差值、松开结束。
    // 全程不用焦点，也不需要窗口被激活。
    if (msg == WM_LBUTTONDOWN) {
        const int cx = (int)(short)LOWORD(lp);
        const int cy = (int)(short)HIWORD(lp);
        if (cy >= 0 && cy < kTitleH && cx < iconHotspotLeftX_) {
            BeginTitleDrag(h);
            return 0;
        }
    }
    if (msg == WM_MOUSEMOVE && dragging_) {
        ContinueTitleDrag(h);
    }
    if ((msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED) && dragging_) {
        EndTitleDrag(h);
        return 0;
    }
    // 鼠标在窗口外松开时收不到 WM_LBUTTONUP，用定时器兜底
    if (msg == WM_TIMER && wp == kDragTimerId && dragging_) {
        // 桌面层不抢前台时，系统可能只派发窗口内的鼠标移动。
        // 轮询屏幕坐标补齐快速拖出窗口的路径，并在松开时提交最后位置。
        ContinueTitleDrag(h);
        if (!(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) EndTitleDrag(h);
        return 0;
    }
    // 启动亮相结束：沉回桌面层
    if (msg == WM_TIMER && wp == kSettleTimerId) {
        KillTimer(h, kSettleTimerId);
        if (store_ && store_->Settings().desktopLayer && !todo_.IsModal()) ApplyLayerMode();
        return 0;
    }

    // (3b) 点窗口里的别处（非输入框）时，结束输入状态
    if (msg == WM_LBUTTONDOWN && typing_.hit && typing_.typing && typing_.typing()) {
        POINT pt{ (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
        if (!typing_.hit(pt.x, pt.y)) {
            if (typing_.key) typing_.key(VK_ESCAPE);   // 让输入框失焦
            EndTyping();
        }
    }

    // (4) Explorer 重启（TaskbarCreated 是 Explorer 注册的消息）后重新应用窗口层次
    if (explorerRestartMsg_ != 0 && msg == explorerRestartMsg_) {
        ApplyLayerMode();
        return 0;
    }

    // (5) 分辨率/DPI 变化：桌面层需要重新摆位
    if (msg == WM_DISPLAYCHANGE || msg == WM_DPICHANGED) {
        SetDockCollapsed(false,false);dock_.edge=BoardDock::None;
        RECT r{};GetWindowRect(h,&r);
        MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi);
        const int w=r.right-r.left,ht=r.bottom-r.top;
        const int x=std::clamp<int>(r.left,mi.rcWork.left,(std::max<int>)(mi.rcWork.left,mi.rcWork.right-w));
        const int y=std::clamp<int>(r.top,mi.rcWork.top,(std::max<int>)(mi.rcWork.top,mi.rcWork.bottom-ht));
        SetWindowPos(h,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        SnapDock();SaveExpandedPosition();
        ApplyLayerMode();
    }

    return CallWindowProcW(prevWndProc_, h, msg, wp, lp);
}

void BoardWindow::ActivateForTyping() {
    if (!win_ || !win_->GetHandle()) return;
    const HWND h = win_->GetHandle();

    // 桌面层窗口带 WS_EX_NOACTIVATE，默认点它不会变前台。
    // 但输入框需要键盘，所以点输入框时：临时去掉 NOACTIVATE、把自己提到前台、
    // 抢到键盘焦点；输入结束（提交或 Esc）后由 UiTodoTab 那边收尾。
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (ex & WS_EX_NOACTIVATE) {
        SetWindowLongPtrW(h, GWL_EXSTYLE, ex & ~WS_EX_NOACTIVATE);
    }
    SetForegroundWindow(h);
    SetFocus(h);
}

void BoardWindow::EndTyping() {
    if (!win_ || !win_->GetHandle()) return;
    // 输入结束：把 WS_EX_NOACTIVATE 还回去，恢复"点它不抢焦点"的桌面层行为。
    // 注意窗口仍然持有键盘焦点直到用户点别处 —— 这是正常的单次输入体验。
    if (store_ && store_->Settings().desktopLayer) {
        const HWND h = win_->GetHandle();
        LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        ex |= WS_EX_NOACTIVATE;
        ex |= WS_EX_TOOLWINDOW;
        ex &= ~WS_EX_APPWINDOW;
        SetWindowLongPtrW(h, GWL_EXSTYLE, ex);
    }
}

void BoardWindow::BeginTitleDrag(HWND h) {
    SetDockCollapsed(false,false);dock_.edge=BoardDock::None;
    KillTimer(h,kDockTimerId);
    POINT cur{};
    GetCursorPos(&cur);
    RECT r{};
    GetWindowRect(h, &r);

    dragAnchorScreen_ = cur;
    dragAnchorRect_ = r;      // 记住屏幕坐标下的窗口位置，用屏幕坐标算差值最稳
    dragging_ = true;
    SetCapture(h);
    // 鼠标可能在窗口外松开，那时收不到 WM_LBUTTONUP，用定时器兜底
    SetTimer(h, kDragTimerId, 50, nullptr);
}

void BoardWindow::ContinueTitleDrag(HWND h) {
    POINT cur{};
    GetCursorPos(&cur);

    const int nx = dragAnchorRect_.left + (cur.x - dragAnchorScreen_.x);
    const int ny = dragAnchorRect_.top + (cur.y - dragAnchorScreen_.y);

    // SWP_NOZORDER 是必须的：桌面层模式下窗口被钉在 z 序最底，
    // 任何会改 z 序的调用都会跟那个策略打架。
    SetWindowPos(h, nullptr, nx, ny, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void BoardWindow::EndTitleDrag(HWND h) {
    if (!dragging_) return;
    dragging_ = false;
    KillTimer(h, kDragTimerId);
    if (GetCapture() == h) ReleaseCapture();

    SnapDock();
    // 记下展开位置，下次启动不恢复成窄条尺寸
    RECT r{};
    if (GetWindowRect(h, &r) && store_) {
        auto& s = store_->Settings();
        s.windowX = r.left;
        s.windowY = r.top;
        store_->SaveSettings();
    }
}

void BoardWindow::ApplyOpacity() {
    if (!win_ || !win_->GetHandle()) return;
    HWND h = win_->GetHandle();

    int op = store_ ? store_->Settings().opacity : 100;
    if (op < 40)  op = 40;
    if (op > 100) op = 100;

    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (op >= 100) {
        // 完全不透明就别挂着 WS_EX_LAYERED 了：分层窗口要多走一遍 DWM 合成，
        // 白白多一层开销，某些驱动下还会闪。
        if (ex & WS_EX_LAYERED) {
            SetWindowLongPtrW(h, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
            SetWindowPos(h, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        return;
    }

    if (!(ex & WS_EX_LAYERED)) {
        SetWindowLongPtrW(h, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    }
    // LWA_ALPHA = 整窗统一透明度。不用 LWA_COLORKEY（那会把某个颜色抠成镂空，
    // 跟我们要的"整块半透明"不是一回事，而且 ID2D1HwndRenderTarget 配它容易出问题）。
    const BYTE a = (BYTE)((op * 255 + 50) / 100);
    SetLayeredWindowAttributes(h, 0, a, LWA_ALPHA);
}

void BoardWindow::NudgeOpacity(int notches) {
    if (!store_ || notches == 0) return;
    auto& cfg = store_->Settings();
    cfg.opacity += notches * 2;          // 一格 2%
    if (cfg.opacity < 40)  cfg.opacity = 40;
    if (cfg.opacity > 100) cfg.opacity = 100;
    store_->SaveSettings();
    ApplyOpacity();
    if (win_ && win_->GetHandle()) InvalidateRect(win_->GetHandle(), nullptr, FALSE);
}

void BoardWindow::ApplyLayerMode() {
    if (!win_ || !win_->GetHandle()) return;

    const auto& cfg = store_->Settings();
    const BoardLayer::Mode mode = cfg.desktopLayer || fullscreenSuppressed_ ? BoardLayer::Mode::Desktop
                                                   : BoardLayer::Mode::TopMost;

    // ★ 顺序很重要：必须先改 VinaUI 的层级标志，再让 BoardLayer 去 SetWindowPos。
    //
    // VinaUI 在 WM_WINDOWPOSCHANGING 里会按自己的 IsTopMost / IsBottom 强行改写
    // hwndInsertAfter（VinaWindow.hpp:690 —— `if (IsTopMost) ... else if (IsBottom) ...`）。
    // 而 BoardLayer::Apply() 内部就会 SetWindowPos 一次，那一下同样会触发
    // WM_WINDOWPOSCHANGING。
    //
    // 原来这里是先 Apply() 再改标志，于是那一次 SetWindowPos 用的是**上一次**的标志：
    //   切到置顶浮层时 IsBottom 还是 true → 被强行按回 HWND_BOTTOM → TOPMOST 设不上；
    //   切回桌面层时 IsTopMost 还是 true → 被强行抬成 HWND_TOPMOST → 反而浮在最上面。
    // 表现就是两种模式的层级**完全反过来**（点 ◆ 切"置顶"，窗口反而更贴底）。
    if (mode == BoardLayer::Mode::Desktop) {
        win_->SetBottom(true);
        win_->SetTopMost(false);
    } else {
        win_->SetTopMost(true);
        win_->SetBottom(false);
    }

    auto r = BoardLayer::Apply(win_->GetHandle(), mode);

    layerNote_ = r.detail;
    if (!r.ok) layerNote_ = L"窗口层次应用失败：" + r.detail;

    // 桌面层下不能开 VinaUI 的"临时浮层"行为（失焦自毁）
    win_->SetActivateFloat(false);

    // 写一份启动日志，桌面层出问题时靠它定位
    BoardLayer::AppendLog(store_->Dir(), win_->GetHandle(), layerNote_);

    // 透明度放在最后：Apply 过程里可能整块改写过 EXSTYLE（回滚快照），
    // 这里再刷一遍保证 WS_EX_LAYERED 一定在。
    ApplyOpacity();

    if(!visible_)ShowWindow(win_->GetHandle(),SW_HIDE);

    if (win_->GetHandle()) {
        InvalidateRect(win_->GetHandle(), nullptr, FALSE);
    }
}

void BoardWindow::ToggleVisible() {
    if (!win_ || !win_->GetHandle()) return;
    const HWND h = win_->GetHandle();

    if(collapsed_) {BringToFront();Refresh(h);return;}

    visible_ = !visible_;
    if (!visible_) {
        SetDockCollapsed(false,false);
        KillTimer(h,11);KillTimer(h,12);
        ShowWindow(h, SW_HIDE);
        SyncQuotaPulse();
        return;
    }

    ShowWindow(h, SW_SHOWNOACTIVATE);

    BringToFront();
    SyncQuotaPulse();
    Refresh(h);
}

void BoardWindow::BringToFront() {
    if (!win_ || !win_->GetHandle()) return;
    const HWND h = win_->GetHandle();
    if(SyncFullscreenSuppression())return;

    visible_=true;
    SetDockCollapsed(false);
    dockLeaveSince_=GetTickCount64();
    ShowWindow(h, SW_SHOWNOACTIVATE);
    // 临时置顶 + 不抢焦点（桌面层窗口本来就不进 Alt-Tab）
    win_->SetBottom(false);win_->SetTopMost(true);
    BoardLayer::Apply(h,BoardLayer::Mode::TopMost);
    ApplyOpacity();
    if(store_->Settings().desktopLayer)SetTimer(h,kSettleTimerId,2500,nullptr);
}

// ---------------------------------------------------------------- 绘制

void BoardWindow::PaintMain(HWND hWnd, ID2D1HwndRenderTarget* hrt) {
    RECT rc{};
    GetClientRect(hWnd, &rc);
    const float W = (float)(dockAnimating_?dock_.expanded.right-dock_.expanded.left:rc.right);
    const float H = (float)(dockAnimating_?dock_.expanded.bottom-dock_.expanded.top:rc.bottom);
    // 动画期间始终按完整尺寸排版，只平移内容和裁剪视口，文字不会挤压重排。
    struct TransformGuard {
        HRT target;D2D1_MATRIX_3X2_F saved;
        explicit TransformGuard(HRT rt):target(rt){target->GetTransform(&saved);}
        ~TransformGuard(){target->SetTransform(saved);}
    } transform(hrt);
    if(dockAnimating_) {
        const int extent=dock_.edge==BoardDock::Top?rc.bottom:rc.right;
        const auto offset=BoardDock::ContentOffset(dock_.edge,(int)W,(int)H,extent);
        hrt->SetTransform(D2D1::Matrix3x2F::Translation((float)offset.x,(float)offset.y)*transform.saved);
    }
    if(collapsed_ && !dockAnimating_) {
        win_->GetPanel()->Set(hWnd,hrt);
        const auto accent=BoardModel::ParseHexColor(store_->Settings().accent,kAccent);
        D2DDrawRoundRect(hrt,0,0,W,H,kContentBg,4,1);
        if(dock_.edge==BoardDock::Top)D2DDrawRoundRect(hrt,W/2-22,2,44,(std::max)(2.0f,H-4),accent,2,0.9f);
        else D2DDrawRoundRect(hrt,2,H/2-22,(std::max)(2.0f,W-4),44,accent,2,0.9f);
        return;
    }
    const float titleH = (float)kTitleH;
    const int stripTop = kTitleH;
    const int stripH = quota_.Height();
    const float tabsTop = (float)(stripTop + stripH);

    const auto& cfg = store_->Settings();
    unsigned long accent = BoardModel::ParseHexColor(cfg.accent, kAccent);
    if (accent == 0) accent = kAccent;
    const COLORREF pillSelBg = (accent == kPrimary) ? kPrimaryContainer : Blend(kSurface, accent, 0.20f);
    const COLORREF pillSelFg = (accent == kPrimary) ? kOnPrimaryContainer : AccentInk(accent);

    // ============================================================
    // 第一步：画完所有 chrome（纯绘制，不 Add 任何控件）。
    // ============================================================

    // ---- M3 浅色顶部与内容底色 ----
    D2DDrawSolidRect(hrt, 0, 0, W, tabsTop + kTabsH, kSurface, 1.0f);
    D2DDrawSolidRect(hrt, 0, tabsTop + kTabsH, W, H - (tabsTop + kTabsH), kSurfaceContainer, 1.0f);

    // ---- 标题栏 ----
    const float iconSz  = 18.0f;
    const float iconGap = 14.0f;
    const float iconsW  = 3 * (iconSz + iconGap) + 16.0f;
    iconHotspotLeftX_ = (int)(std::max)(0.0f, W - iconsW - 6.0f);
    DrawBoardTitle(hrt, 16, (titleH - 22) / 2, (std::max)(70.0f, W - 16 - iconsW), accent);

    if (store_->LastSaveFailed()) {
        const float warnX = 175.0f;
        const float warnW = (std::max)(60.0f, W - iconsW - 12.0f - warnX);
        BoardText::Draw(hrt, L"\x26A0 无法保存", warnX,
                        (titleH - (float)kFsSmall) / 2.0f,
                        warnW, (float)kFsSmall, kError);
    }

    // ---- 标题栏右侧线性图标 + M3 圆形 state layer ----
    const float iconY = (titleH - iconSz) / 2.0f;
    float iconX = W - 14.0f - iconSz;
    const float closeX = iconX;
    if (btnClose_ && btnClose_->Hovered())
        D2DDrawRoundRect(hrt, closeX - 6.0f, iconY - 6.0f, 30.0f, 30.0f, kOnSurface, 15.0f, kStateHover);
    BoardText::Draw(hrt, L"\u2715", closeX, iconY + 1.0f, iconSz + 2.0f, 14.0f,
                    kOnSurfaceVariant, 1.0f, DWRITE_FONT_WEIGHT_LIGHT, true);
    iconX -= (iconSz + iconGap);
    const float dirX = iconX;
    if (btnDir_ && btnDir_->Hovered())
        D2DDrawRoundRect(hrt, dirX - 6.0f, iconY - 6.0f, 30.0f, 30.0f, kOnSurface, 15.0f, kStateHover);
    BoardText::Draw(hrt, L"\u25A3", dirX, iconY + 1.0f, iconSz + 2.0f, 14.0f,
                    kOnSurfaceVariant, 1.0f, DWRITE_FONT_WEIGHT_LIGHT, true);
    iconX -= (iconSz + iconGap);
    const float pinX = iconX;
    if (btnPin_ && btnPin_->Hovered())
        D2DDrawRoundRect(hrt, pinX - 6.0f, iconY - 6.0f, 30.0f, 30.0f, kOnSurface, 15.0f, kStateHover);
    BoardText::Draw(hrt, L"\u25C6", pinX, iconY + 1.0f, iconSz + 2.0f, 14.0f,
                    cfg.desktopLayer ? AccentInk(accent) : kOnSurfaceVariant, 1.0f, DWRITE_FONT_WEIGHT_NORMAL, true);

    // ---- M3 胶囊分段页签（无底部分隔线）----
    const float trackX = 16.0f, trackY = tabsTop + 4.0f, trackW = W - 32.0f, trackH = 36.0f;
    D2DDrawRoundRect(hrt, trackX, trackY, trackW, trackH, kSurfaceContainerHigh, trackH / 2.0f, 1.0f);

    const int unread = (int)store_->Data().unread.size();
    const wchar_t* tabNames[2] = { L"公告", L"待办" };
    const float segW = (trackW - 6.0f) / 2.0f;
    const float tabColW = W / 2.0f;
    const bool hasUnread = (unread > 0);

    for (int i = 0; i < 2; ++i) {
        const float sx = trackX + 3.0f + i * segW;
        const bool  on = (i == activeTab_);

        if (on) {
            D2DDrawRoundRect(hrt, sx, trackY + 3.0f, segW, trackH - 6.0f,
                             pillSelBg, (trackH - 6.0f) / 2.0f, 1.0f);
        } else if (tabBtns_[i] && tabBtns_[i]->Hovered()) {
            D2DDrawRoundRect(hrt, sx, trackY + 3.0f, segW, trackH - 6.0f,
                             kOnSurface, (trackH - 6.0f) / 2.0f, kStateHover);
        }
        const bool showCount = i == 0 && hasUnread;
        constexpr float labelWidth = 36.0f;
        const float badgeW = showCount ? (unread > 99 ? 30.0f : 22.0f) : 0.0f;
        const float gapW = showCount ? 6.0f : 0.0f;
        const float groupX = sx + (segW - labelWidth - gapW - badgeW) / 2.0f;
        BoardText::Draw(hrt, tabNames[i], groupX, trackY + 9.0f, labelWidth, 14.0f,
                        on ? pillSelFg : kOnSurfaceVariant, 1.0f,
                        on ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL, true);
        if (showCount) {
            const auto number = unread > 99 ? std::wstring(L"99+") : std::to_wstring(unread);
            D2DDrawRoundRect(hrt, groupX + labelWidth + gapW, trackY + 9.0f, badgeW, 18.0f, accent, 9.0f, 1.0f);
            BoardText::Draw(hrt, number, groupX + labelWidth + gapW, trackY + 10.0f, badgeW, 11.0f,
                            kSurface, 1.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
        }
    }

    // ============================================================
    // 第二步：绑定面板并挂控件（从这里开始才有控件自绘）
    // ============================================================
    win_->GetPanel()->Set(hWnd, hrt);

    // 常驻 AI 额度倒计时横带
    const int64_t nowSec = BoardModel::NowUnix();
    bool anyUrgent = false;
    for (const auto& q : cfg.quotas) {
        if (q.enabled && BoardQuota::IsUrgent(BoardQuota::Remaining(q, nowSec))) { anyUrgent = true; break; }
    }
    quota_.Layout(0, stripTop, (int)W);
    quota_.onEdit = [this](int idx) {
        pendingQuotaEdit_ = idx;
        if (hwnd_) PostMessageW(hwnd_, kMsgEditQuota, 0, 0);
    };
    quota_.onReset = [this](int idx) {
        if (!store_) return;
        auto& qs = store_->Settings().quotas;
        if (idx < 0 || idx >= (int)qs.size()) return;
        qs[idx].anchor = BoardModel::NowUnix();
        store_->SaveSettings();
        neko_.TriggerHappy();
        SyncQuotaPulse();
        if (hwnd_) Refresh(hwnd_);
    };
    quota_.Paint(hWnd, hrt, win_->GetPanel(), cfg.quotas, cfg.QuotaPalette(), nowSec, QuotaPulse(), QuotaSpinRad());


    // 页签热区
    for (int i = 0; i < 2; ++i) {
        if (!tabBtns_[i]) tabBtns_[i] = std::make_shared<ClickCatcher>();
        tabBtns_[i]->Set((int)(i * tabColW), (int)tabsTop, (int)tabColW, kTabsH,
            [this, i]() {
                if (activeTab_ == i) return;
                activeTab_ = i;
                store_->Settings().lastTab = i;
                store_->SaveSettings();
                if (win_ && win_->GetHandle()) Refresh(win_->GetHandle());
            });
        win_->GetPanel()->Add(tabBtns_[i]);
    }

    // 标题栏图标的透明热区
    AttachIconHotspot(btnClose_, win_->GetPanel(), closeX, iconY, iconSz,
        [this]() { PostMessageW(hwnd_,WM_CLOSE,0,0); });
    {
        const std::wstring dir = store_->Dir();
        AttachIconHotspot(btnDir_, win_->GetPanel(), dirX, iconY, iconSz,
            [dir]() {
                ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            });
    }
    AttachIconHotspot(btnPin_, win_->GetPanel(), pinX, iconY, iconSz,
        [this]() {
            auto& s = store_->Settings();
            s.desktopLayer = !s.desktopLayer;
            store_->SaveSettings();
            ApplyLayerMode();
            if (win_ && win_->GetHandle()) Refresh(win_->GetHandle());
        });

    // ---- 内容区 ----
    const int contentX = 8;
    const int contentY = (int)tabsTop + kTabsH + 4;
    const int contentW = (int)(W - 16.0f);
    const int contentH = (int)(H - contentY - 6.0f);
    if (contentW < 60 || contentH < 60) return;

    if (activeTab_ == 0) {
        announce_.Layout(contentX, contentY, contentW, contentH);
        announce_.Paint(hWnd, hrt, win_->GetPanel());
    } else {
        todo_.Layout(contentX, contentY, contentW, contentH);
        todo_.Paint(hWnd, hrt, win_->GetPanel());
    }

    // 右下角悬浮异瞳猫猫挂件（位于底栏上方，不挡「添加」「刷新」按钮）
    const int nekoSz = 68;
    const int nekoX = (int)W - nekoSz - 10;
    const int nekoY = (int)H - nekoSz - (activeTab_ == 1 ? 82 : 48);
    if (nekoX > 0 && nekoY > contentY) {
        neko_.Layout(nekoX, nekoY, nekoSz);
        neko_.Paint(hWnd, hrt, win_->GetPanel(), GetTickCount64(), anyUrgent);
    }

}

void BoardWindow::SaveExpandedPosition() {
    if(!hwnd_ || !store_)return;
    RECT r=dock_.expanded;
    if(!collapsed_ && !dockAnimating_)GetWindowRect(hwnd_,&r);
    store_->Settings().windowX=r.left;store_->Settings().windowY=r.top;
    store_->SaveSettings();
}

void BoardWindow::SnapDock() {
    if(!hwnd_ || !store_)return;
    SetDockCollapsed(false,false);
    RECT r{};GetWindowRect(hwnd_,&r);
    dock_={BoardDock::None,r};
    if(store_->Settings().edgeHide) {
        MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi);
        dock_=BoardDock::Snap(r,mi.rcWork,(int)(18*gScale));
    }
    if(dock_.edge!=BoardDock::None) {
        const auto& target=dock_.expanded;
        SetWindowPos(hwnd_,nullptr,target.left,target.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        SetTimer(hwnd_,kDockTimerId,100,nullptr);
    } else KillTimer(hwnd_,kDockTimerId);
    dockLeaveSince_=GetTickCount64();dockHoverSince_=0;
    ApplyLayerMode();
}

void BoardWindow::ApplyDockExtent(int extent) {
    const RECT r=BoardDock::Reveal(dock_.expanded,dock_.edge,extent);
    SetWindowPos(hwnd_,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
    InvalidateRect(hwnd_,nullptr,FALSE);
}

void BoardWindow::SetDockCollapsed(bool collapse,bool animate) {
    if(!hwnd_ || (collapse && dock_.edge==BoardDock::None))return;
    if(collapsed_==collapse && (!dockAnimating_ || animate))return;
    if(collapse && !dockAnimating_ && !collapsed_)GetWindowRect(hwnd_,&dock_.expanded);
    RECT current{};GetWindowRect(hwnd_,&current);
    collapsed_=collapse;
    const int full=dock_.edge==BoardDock::Top?dock_.expanded.bottom-dock_.expanded.top:dock_.expanded.right-dock_.expanded.left;
    const int strip=(std::max)(6,(int)(8*gScale));
    dockAnimationFrom_=dock_.edge==BoardDock::Top?current.bottom-current.top:current.right-current.left;
    dockAnimationTo_=collapse?strip:full;
    dockAnimationStarted_=std::chrono::steady_clock::now();
    dockAnimationDuration_=(ULONGLONG)(std::max)(60,(int)((collapse?160.0:120.0)*std::abs(dockAnimationTo_-dockAnimationFrom_)/(std::max)(1,full-strip)));
    BOOL systemAnimations=TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&systemAnimations,0);
    KillTimer(hwnd_,11);KillTimer(hwnd_,12);
    StopDockAnimationClock();
    dockLastRenderedExtent_=dockAnimationFrom_;
    dockHoverSince_=0;dockLeaveSince_=GetTickCount64();
    if(!animate || !systemAnimations || dockAnimationFrom_==dockAnimationTo_) {
        dockAnimating_=false;ApplyDockExtent(dockAnimationTo_);SyncQuotaPulse();return;
    }
    dockAnimating_=true;
    SyncQuotaPulse();
    if(!StartDockAnimationClock() && !SetTimer(hwnd_,kDockAnimationTimerId,15,nullptr)) {
        dockAnimating_=false;ApplyDockExtent(dockAnimationTo_);SyncQuotaPulse();return;
    }
    InvalidateRect(hwnd_,nullptr,FALSE);
}

void CALLBACK BoardWindow::DockFrameCallback(void* context,BOOLEAN) {
    auto* board=static_cast<BoardWindow*>(context);
    // 后台时钟只投递消息；绘制仍在 UI 线程。最多挂起一帧，繁忙时不堆积。
    if(!board->dockFramePending_.exchange(true) && !PostMessageW(board->hwnd_,kMsgDockFrame,0,0))
        board->dockFramePending_=false;
}

bool BoardWindow::StartDockAnimationClock() {
    int refresh=60;
    MONITORINFOEXW monitor{};monitor.cbSize=sizeof(monitor);
    if(GetMonitorInfoW(MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST),&monitor)) {
        if(HDC dc=CreateDCW(L"DISPLAY",monitor.szDevice,nullptr,nullptr)) {
            const int actual=GetDeviceCaps(dc,VREFRESH);if(actual>1)refresh=actual;
            DeleteDC(dc);
        }
    }
    const DWORD interval=(DWORD)(std::max)(4,1000/std::clamp(refresh,60,240));
    dockFramePending_=false;
    dockFrameClock_=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_MODIFY_STATE|SYNCHRONIZE);
    if(!dockFrameClock_)return false;
    LARGE_INTEGER due{};due.QuadPart=-(LONGLONG)interval*10000;
    if(SetWaitableTimerEx(dockFrameClock_,&due,(LONG)interval,nullptr,nullptr,nullptr,0) &&
        RegisterWaitForSingleObject(&dockFrameWait_,dockFrameClock_,DockFrameCallback,this,INFINITE,WT_EXECUTEINWAITTHREAD))return true;
    StopDockAnimationClock();return false;
}

void BoardWindow::StopDockAnimationClock() {
    if(hwnd_)KillTimer(hwnd_,kDockAnimationTimerId);
    if(dockFrameClock_)CancelWaitableTimer(dockFrameClock_);
    // 回调不等待 UI；等待它退出后，关闭窗口或反向动画都不会访问失效对象。
    if(dockFrameWait_) {UnregisterWaitEx(dockFrameWait_,INVALID_HANDLE_VALUE);dockFrameWait_=nullptr;}
    if(dockFrameClock_) {CloseHandle(dockFrameClock_);dockFrameClock_=nullptr;}
    dockFramePending_=false;
}

void BoardWindow::TickDockAnimation() {
    if(SyncFullscreenSuppression())return;
    if(!dockAnimating_){StopDockAnimationClock();return;}
    const auto elapsed=(ULONGLONG)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-dockAnimationStarted_).count();
    const int extent=BoardDock::AnimateExtent(dockAnimationFrom_,dockAnimationTo_,elapsed,dockAnimationDuration_);
    if(elapsed>=dockAnimationDuration_) {
        dockAnimating_=false;StopDockAnimationClock();
        dockLeaveSince_=GetTickCount64();
    }
    if(extent!=dockLastRenderedExtent_ || !dockAnimating_) {
        dockLastRenderedExtent_=extent;
        ApplyDockExtent(extent);
        UpdateWindow(hwnd_);
    }
}

bool BoardWindow::IsPointerOverBoard(POINT point) const {
    const HWND hit=WindowFromPoint(point);
    return hit && (hit==hwnd_ || IsChild(hwnd_,hit));
}

bool BoardWindow::SyncFullscreenSuppression() {
    if(!hwnd_ || !store_)return false;
    const auto now=GetTickCount64();
    if(lastFullscreenCheck_ && now-lastFullscreenCheck_<250)return fullscreenSuppressed_;
    lastFullscreenCheck_=now;
    // 独占 D3D 全屏有系统状态可查询；无边框全屏再用前台客户区覆盖范围补充。
    QUERY_USER_NOTIFICATION_STATE notificationState=QUNS_ACCEPTS_NOTIFICATIONS;
    bool blocked=SUCCEEDED(SHQueryUserNotificationState(&notificationState)) && notificationState==QUNS_RUNNING_D3D_FULL_SCREEN;
    const HWND foreground=GetForegroundWindow();
    DWORD foregroundPid=0;
    if(foreground)GetWindowThreadProcessId(foreground,&foregroundPid);
    if(foreground && foregroundPid!=GetCurrentProcessId() && IsWindowVisible(foreground) && !IsIconic(foreground)) {
        wchar_t cls[64]{};GetClassNameW(foreground,cls,64);
        // Explorer 的桌面和任务栏本身也可能覆盖屏幕，不应当作全屏应用。
        if(wcscmp(cls,L"Progman") && wcscmp(cls,L"WorkerW") &&
            wcscmp(cls,L"Shell_TrayWnd") && wcscmp(cls,L"Shell_SecondaryTrayWnd")) {
            RECT board=dock_.expanded,client{};
            if(dock_.edge==BoardDock::None)GetWindowRect(hwnd_,&board);
            MONITORINFO monitor{sizeof(monitor)};
            if(GetMonitorInfoW(MonitorFromRect(&board,MONITOR_DEFAULTTONEAREST),&monitor) && GetClientRect(foreground,&client)) {
                POINT origin{0,0};
                if(ClientToScreen(foreground,&origin)) {
                    OffsetRect(&client,origin.x,origin.y);
                    blocked=blocked || BoardDock::CoversMonitor(client,monitor.rcMonitor);
                }
            }
        }
    }
    if(blocked!=fullscreenSuppressed_) {
        fullscreenSuppressed_=blocked;
        dockHoverSince_=0;dockLeaveSince_=GetTickCount64();
        if(blocked) {
            KillTimer(hwnd_,kSettleTimerId);
            KillTimer(hwnd_,11);KillTimer(hwnd_,12);
            if(dock_.edge!=BoardDock::None)SetDockCollapsed(true,false);
        }
        ApplyLayerMode();
        SyncQuotaPulse();
    }
    return blocked;
}

void BoardWindow::TickDock() {
    if(SyncFullscreenSuppression())return;
    if(!visible_ || dragging_ || menuOpen_ || todo_.IsModal() || dock_.edge==BoardDock::None)return;
    const auto now=GetTickCount64();
    if(typing_.typing && typing_.typing()) {dockLeaveSince_=now;return;}
    RECT r{};GetWindowRect(hwnd_,&r);POINT p{};GetCursorPos(&p);
    const bool inside=PtInRect(&r,p)!=FALSE && IsPointerOverBoard(p);
    if(dockAnimating_) {
        if(collapsed_ && inside)SetDockCollapsed(false);
        return;
    }
    if(collapsed_) {
        if(inside) {if(!dockHoverSince_)dockHoverSince_=now;if(now-dockHoverSince_>=40)SetDockCollapsed(false);}
        else dockHoverSince_=0;
    } else {
        if(inside || (GetAsyncKeyState(VK_LBUTTON)&0x8000))dockLeaveSince_=now;
        else if(now-dockLeaveSince_>=800)SetDockCollapsed(true);
    }
}

void BoardWindow::TickMaintenance() {
    if(!hwnd_ || !store_)return;
    SyncFullscreenSuppression();
    RECT r{};GetWindowRect(hwnd_,&r);POINT p{};GetCursorPos(&p);
    if(!fullscreenSuppressed_ && visible_ && !collapsed_ && !dockAnimating_ && ((PtInRect(&r,p) && IsPointerOverBoard(p)) || todo_.IsTyping()))SetTimer(hwnd_,11,33,nullptr);
    else {KillTimer(hwnd_,11);KillTimer(hwnd_,12);}
    const auto now=BoardModel::NowUnix();
    if(now-lastMaintenance_>=5) {
        lastMaintenance_=now;
        if(dock_.edge==BoardDock::None && store_->Settings().desktopLayer && !BoardLayer::IsDesktopLayerAlive(hwnd_))ApplyLayerMode();
        wchar_t offline[8]{};
        if(!GetEnvironmentVariableW(L"POGGET_BOARD_OFFLINE",offline,8) && !announce_.IsRefreshing()) {
            if(store_->ConsumeTrigger())announce_.RefreshNow(true);
            else if(ShouldFetchNow())announce_.RefreshNow(false);
        }
    }
    if(announce_.PollRefresh())InvalidateRect(hwnd_,nullptr,FALSE);
    bool anyUnderDay = false;
    for (const auto& q : store_->Settings().quotas) {
        if (q.enabled && BoardQuota::IsUnderDay(BoardQuota::Remaining(q, now))) { anyUnderDay = true; break; }
    }
    if (anyUnderDay) {
        lastVisualMinute_ = now / 60;
        if (visible_ && !collapsed_ && !dockAnimating_ && !fullscreenSuppressed_)
            InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (now / 60 != lastVisualMinute_) {
        lastVisualMinute_ = now / 60;
        if (visible_ && !collapsed_) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    SyncQuotaPulse();
}

void BoardWindow::SyncQuotaPulse() {
    if (!hwnd_ || !store_) return;
    BOOL animOn = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animOn, 0);
    // 窗口可见且展开时统一以 30fps 驱动旋转圆环、猫猫浮动与 <1h 红色呼吸；隐藏/贴边/全屏即刻停表
    const bool needAnim = (animOn != FALSE) && visible_ && !collapsed_ && !dockAnimating_ && !fullscreenSuppressed_;
    if (needAnim && !pulseRunning_) {
        pulseStart_ = GetTickCount64();
        pulseRunning_ = true;
        SetTimer(hwnd_, kQuotaPulseTimerId, 33, nullptr);
    } else if (!needAnim && pulseRunning_) {
        KillTimer(hwnd_, kQuotaPulseTimerId);
        pulseRunning_ = false;
    }
}

float BoardWindow::QuotaPulse() const {
    if (!pulseRunning_) return 1.0f;
    const double phase = (double)((GetTickCount64() - pulseStart_) % 1600) / 1600.0;
    return 0.5f + 0.5f * (float)std::cos(6.283185307179586 * phase);
}

float BoardWindow::QuotaSpinRad() const {
    if (!pulseRunning_) return -1.5707963f; // 静止时从 12 点钟方向起画
    const double phase = (double)((GetTickCount64() - pulseStart_) % 6000) / 6000.0;
    return -1.5707963f + (float)(6.283185307179586 * phase);
}

void BoardWindow::OpenPendingQuotaEdit() {
    if (!pendingQuotaEdit_ || !store_ || !hwnd_ || menuOpen_) return;
    const int idx = *pendingQuotaEdit_;
    pendingQuotaEdit_.reset();
    menuOpen_ = true;
    auto copy = store_->Settings().quotas;
    const bool ok = BoardQuotaDialog::Show(hwnd_, copy, idx);
    menuOpen_ = false;
    if (ok) {
        store_->Settings().quotas = std::move(copy);
        store_->SaveSettings();
        SyncQuotaPulse();
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}
