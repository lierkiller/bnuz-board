// BoardWindow.hpp - 主窗口
#pragma once

#include "BoardPch.hpp"
#include "BoardStore.hpp"
#include "UiAnnounceTab.hpp"
#include "UiTodoTab.hpp"
#include "UiQuotaStrip.hpp"
#include "UiNekoWidget.hpp"
#include "BoardDock.hpp"

#include "BoardResource.h"   // 必须在 VinaWindow.hpp 之前：它的 InitTrayIcon 用到 IDI_BOARDAPP
#include <VinaWindow.hpp>

#include <memory>
#include <atomic>
#include <chrono>
#include <string>
#include <vector>

// 完全透明的事件热区控件（实现见 BoardWindow.cpp）。
// 不用 VinaButton 是因为它会强制画卡片外观，拿它做"隐形按钮"会盖住自绘的 chrome。
namespace BoardWindowCtl { class ClickCatcher; }

// VinaUI 给这个窗口注册的类名（单实例锁靠它找回已有窗口）
inline constexpr const wchar_t* kBoardWindowClass = L"Pogget.Vina.Board.Class";

// 第二个实例启动时发给已有窗口，让它"露个面"。
// 单实例锁为什么必须有，见 App.cpp 里 CreateMutexW 那段注释。
inline constexpr UINT kMsgShowYourself = WM_APP + 2;

class BoardWindow {
public:
    BoardWindow();
    ~BoardWindow();

    bool Init(BoardStore* store, HINSTANCE hInst);
    int  Run();

    // 外部打开链接（默认浏览器）
    static bool OpenExternal(const std::wstring& url);

    // 现在该不该抓
    bool ShouldFetchNow() const;

    // 打字支持。
    // **桌面层窗口不是前台窗口，Windows 就不会给它送键盘消息**，所以 VinaEdit
    // 那套"点一下拿焦点、靠 WM_CHAR 收字"在桌面层下走不通。这里由 UiTodoTab 注入
    // 一组回调，窗口过程拿到按键直接喂进输入框（同时也会尝试正常激活窗口）。
    struct TypingHost {
        std::function<bool(int, int)>      hit;    // 客户区坐标是否落在输入框
        std::function<void(int, int)>      begin;  // 开始输入
        std::function<bool(unsigned long)> key;    // 虚拟键
        std::function<bool(wchar_t)>       chr;    // 字符
        std::function<bool()>              typing; // 是否正在输入
    };
    void SetTypingHost(TypingHost host) { typing_ = std::move(host); }

private:
    void PaintMain(HWND hWnd, ID2D1HwndRenderTarget* hrt);
    void ToggleVisible();
    void ApplyLayerMode();   // 按设置应用桌面层 / 置顶浮层
    void ApplyOpacity();     // 按设置应用窗口半透明（WS_EX_LAYERED + LWA_ALPHA）
    void NudgeOpacity(int notches);   // Ctrl+滚轮 微调透明度，写回设置
    void BringToFront();     // 临时浮到最上面（托盘唤出时用）

    // 消息接管：SetWindowLongPtr 子类化。
    // 不用 VinaUI 的 SetExtraMsg —— 实测它注册的回调从来不会被调用。
    void InstallMessageHook();
    static LRESULT CALLBACK HookedWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleHookedMessage(HWND h, UINT msg, WPARAM wp, LPARAM lp);
    WNDPROC prevWndProc_ = nullptr;
    HWND    hwnd_ = nullptr;
    TypingHost typing_{};      // 由 UiTodoTab 注入的打字接口
    bool    hooked_ = false;
    static inline BoardWindow* s_instance_ = nullptr;

    // 把窗口激活并抢到键盘焦点（桌面层窗口点输入框时才做）
    void ActivateForTyping();
    // 输入结束：把 WS_EX_NOACTIVATE 还回去，恢复桌面层"点它不抢焦点"的行为
    void EndTyping();

    // 标题栏拖动（自绘：桌面层窗口不能被激活，VinaUI 那套 HTCAPTION 移动循环不适用）
    void BeginTitleDrag(HWND h);
    void ContinueTitleDrag(HWND h);
    void EndTitleDrag(HWND h);
    void ApplyAutoStart(bool on);
    bool IsAutoStartOn() const;
    void ShowTrayMenu();     // 托盘右键菜单（自启开关 / 打开数据文件夹 / 退出）
    void SnapDock();
    void SetDockCollapsed(bool collapsed,bool animate=true);
    void TickDockAnimation();
    bool StartDockAnimationClock();
    void StopDockAnimationClock();
    static void CALLBACK DockFrameCallback(void* context,BOOLEAN);
    void ApplyDockExtent(int extent);
    void TickDock();
    bool SyncFullscreenSuppression();
    bool IsPointerOverBoard(POINT point) const;
    void TickMaintenance();
    void SaveExpandedPosition();
    void SyncQuotaPulse();
    float QuotaPulse() const;
    float QuotaSpinRad() const;
    void OpenPendingQuotaEdit();

    VinaWindow* win_ = nullptr;
    BoardStore* store_ = nullptr;

    UiAnnounceTab announce_;
    UiTodoTab     todo_;
    UiQuotaStrip  quota_;
    UiNekoWidget  neko_;

    // 常驻控件：VinaUI 的父面板每帧 Set() 会清空控件表，
    // 所以每个控件必须每帧重新 Add，但对象本身要常驻（否则无法累积悬浮/按压缩放动画）。
    std::shared_ptr<VinaCaptionBar> caption_;
    std::shared_ptr<BoardWindowCtl::ClickCatcher> tabBtns_[2];  // 页签热区（自绘 + 透明热区）
    std::shared_ptr<BoardWindowCtl::ClickCatcher> btnPin_;
    std::shared_ptr<BoardWindowCtl::ClickCatcher> btnDir_;
    std::shared_ptr<BoardWindowCtl::ClickCatcher> btnClose_;

    int activeTab_ = 0;
    int64_t lastTriggerCheck_ = 0;
    int  newBadge_ = 0;
    bool visible_ = true;
    bool firstFetchDone_ = false;
    static constexpr UINT_PTR kDragTimerId   = 0xB0A1;
    static constexpr UINT_PTR kSettleTimerId = 0xB0A2;   // 启动亮相后沉回桌面层
    static constexpr UINT_PTR kMaintenanceTimerId = 0xB0A3;
    static constexpr UINT_PTR kDockTimerId = 0xB0A4;
    static constexpr UINT_PTR kDockAnimationTimerId = 0xB0A5;
    static constexpr UINT_PTR kQuotaPulseTimerId    = 0xB0A6;
    static constexpr UINT kMsgDockFrame = WM_APP+21;
    static constexpr UINT kMsgEditQuota = WM_APP+22;
    bool pulseRunning_ = false;
    ULONGLONG pulseStart_ = 0;
    std::optional<int> pendingQuotaEdit_;
    HANDLE dockFrameClock_=nullptr;
    HANDLE dockFrameWait_=nullptr;
    std::atomic_bool dockFramePending_{false};
    int dockLastRenderedExtent_=-1;
    BoardDock::Position dock_{};
    bool collapsed_=false, menuOpen_=false;
    bool fullscreenSuppressed_=false;
    ULONGLONG lastFullscreenCheck_=0;
    bool dockAnimating_=false;
    bool dockSuppressClick_=false;
    int dockAnimationFrom_=0,dockAnimationTo_=0;
    std::chrono::steady_clock::time_point dockAnimationStarted_{};
    ULONGLONG dockAnimationDuration_=0;
    ULONGLONG dockHoverSince_=0,dockLeaveSince_=0;
    int64_t lastMaintenance_=0,lastVisualMinute_=-1;

    UINT explorerRestartMsg_ = 0;  // Explorer 广播的 TaskbarCreated
    bool dragging_ = false;
    POINT dragAnchorScreen_{};     // 按下时的鼠标屏幕坐标
    RECT  dragAnchorRect_{};       // 按下时的窗口屏幕矩形
    int   iconHotspotLeftX_ = 0;   // 标题栏右侧图标区的左边界（拖动只认它左边）
    std::wstring layerNote_;        // 桌面层应用结果说明（自检/日志用）
    int  layerRecheckSec_ = 0;      // Explorer 重启后重新挂载的节流计数
};
