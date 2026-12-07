#include "BoardPch.hpp"
// DesktopLayer.hpp - 让窗口"待在桌面上"而不是"永远盖在最上面"
//
// 本体 Pogget 的收纳盒有两种窗口模式（它的设置里能看到这两个选项）：
//   * "Classic (Default)"            —— 待在桌面层，普通窗口会把它盖住
//   * "Remain Visible on Show Desktop" —— 按 Win+D 显示桌面后仍然可见
// 对应配置字段是 `IsEmbeddedLayer` / `CompatibleLayer`。
//
// 我们这里实现同样的两种模式：
//
//   DesktopLayer = true  （默认，跟本体一致）
//     把窗口挂到 Explorer 的桌面层（WorkerW）、或退而求其次挂到 Progman/桌面窗口，
//     再用 WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW 让它不抢焦点、不进 Alt-Tab。
//     效果：像桌面上的一张贴纸 —— 普通窗口能盖住它，点它不会切换前台程序。
//
//   DesktopLayer = false
//     普通置顶浮层（早期行为）。
//
// 关键技术点（踩过的坑都写在注释里）：
//   1) VinaWindow::Create() 里 WS_EX_TOPMOST 那套只在 WM_WINDOWPOSCHANGING 里改
//      hwndInsertAfter，而窗口创建后如果没有发生 SetWindowPos，这个改动永远不会生效 ——
//      结果是"看起来置顶，实际没有"。所以必须自己显式调一次 SetWindowPos。
//   2) 挂到 WorkerW 之后窗口变成子窗口，坐标系会跟着父窗口走。
//      为了不让绘制逻辑出现偏移，挂载时把屏幕坐标换算成相对父窗口的坐标再 SetWindowPos。
//   3) 挂载后如果窗口还没显示过，必须先 ShowWindow 拿到有效的窗口矩形再换算。
#pragma once
#include <Windows.h>
#include <string>

namespace BoardLayer {

    // 窗口层次模式
    enum class Mode {
        Desktop,   // 桌面层（跟本体收纳盒一致）
        TopMost,   // 普通置顶浮层
    };

    struct ApplyResult {
        bool ok = false;
        Mode applied = Mode::TopMost;
        std::wstring detail;   // 给人看的一句话说明（写进日志/自检输出）
        HWND parent = nullptr; // 实际挂到的父窗口，nullptr 表示没挂
    };

    // 把窗口设置成桌面层（钉在 z 序最底 + 不抢焦点 + 长期不参与 z 序变更）。
    // 具体做法与"为什么不做 WorkerW 挂载"的理由见 .cpp 里的长注释。
    ApplyResult MakeDesktopLayer(HWND hwnd);

    // 普通置顶浮层
    void MakeTopMost(HWND hwnd);

    // 把窗口沉到 z 序底部
    void SinkToBottom(HWND hwnd);

    // 长期钉住"不参与 z 序变更"。
    // 打开后，窗口的 WM_WINDOWPOSCHANGING 处理会给 WINDOWPOS 加 SWP_NOZORDER，
    // 等于永久拒绝被提到前台 —— 比单次 SetWindowPos(HWND_BOTTOM) 持久得多。
    // BoardWindow 的消息钩子会调 IsNoZOrderPinned 判断要不要钉。
    void ApplyNoZOrderPin(HWND hwnd, bool on);
    bool IsNoZOrderPinned(HWND hwnd);

    // 按模式应用
    ApplyResult Apply(HWND hwnd, Mode mode);

    // 窗口层次是否还健康（不需要重新应用就返回 true）
    bool IsDesktopLayerAlive(HWND hwnd);

    // 一次性把窗口层次现状描述出来（排查用，也是启动日志的内容）
    //   hwnd : 窗口
    //   out  : 多行文本
    void Describe(HWND hwnd, std::wstring& out);

    // 把 Describe 的内容追加写到 <dir>\layer.log（每次启动一份，方便回溯）
    void AppendLog(const std::wstring& dir, HWND hwnd, const std::wstring& note);

} // namespace BoardLayer
