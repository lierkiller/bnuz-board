#include "BoardPch.hpp"
// DesktopLayer.cpp - 桌面层实现
#include "DesktopLayer.hpp"

#include <algorithm>

namespace BoardLayer {

    namespace {

        // 窗口属性名：标记"此窗口不参与 z 序变更"
        constexpr const wchar_t* kNoZOrderPinProp = L"PoggetBoard.NoZOrderPin";


        // ---- 找 Explorer 那个"桌面图标宿主"窗口 ----
        //
        // 桌面这一层有三个关键窗口：
        //   Progman            —— 桌面管理窗口（Win+D"显示桌面"靠它）
        //   SHELLDLL_DefView   —— 真正装桌面图标的窗口，可能是 Progman 的子窗口，
        //                         也可能是某个 WorkerW 的子窗口
        //   WorkerW            —— 背景层。给 Progman 发 0x052C 会让 Explorer 再拆一个出来
        //
        // 标准做法（Rainmeter / Wallpaper Engine 那一系都用这个）：
        //   1) 给 Progman 发 0x052C，让它拆出 WorkerW；
        //   2) 枚举顶层窗口，找"带 SHELLDLL_DefView 子窗口的那个窗口"（记作 W1）；
        //   3) 取 W1 在 z 序里的**下一个 WorkerW 兄弟** —— 那才是空的、可以挂的。
        //      直接挂 W1 会把桌面图标一起盖住。
        struct Found {
            HWND defView      = nullptr;   // SHELLDLL_DefView
            HWND defViewOwner = nullptr;   // SHELLDLL_DefView 所在的那个顶层窗口
            HWND host         = nullptr;   // 可以安全挂载的空 WorkerW
        };

        BOOL CALLBACK EnumProc(HWND top, LPARAM lp) {
            auto* f = reinterpret_cast<Found*>(lp);
            if (f->defView) return FALSE;   // 已找到

            HWND def = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
            if (def) {
                f->defView = def;
                f->defViewOwner = top;
                return FALSE;
            }
            return TRUE;
        }

        bool ClassIs(HWND h, const wchar_t* want) {
            wchar_t cn[64]{};
            if (!GetClassNameW(h, cn, 64)) return false;
            return _wcsicmp(cn, want) == 0;
        }

        Found FindDesktopHost(bool spawnWorkerW) {
            Found f;

            HWND progman = FindWindowW(L"Progman", nullptr);

            // 0x052C 是未公开消息，从 Win7 到 Win11 25H2 一直有效。
            // 两个落点都发一遍（不同 Windows 版本认的不一样）。
            if (spawnWorkerW && progman) {
                DWORD_PTR result = 0;
                SendMessageTimeoutW(progman, 0x052C, 0, 0,
                                    SMTO_NORMAL, 1000, &result);
                SendMessageTimeoutW(progman, 0x052C, 0, 1,
                                    SMTO_NORMAL, 1000, &result);
            }

            EnumWindows(EnumProc, reinterpret_cast<LPARAM>(&f));
            if (!f.defView) return f;

            // W1 在 z 序里的下一个 WorkerW 兄弟就是空的那层
            for (HWND n = GetWindow(f.defViewOwner, GW_HWNDNEXT); n; n = GetWindow(n, GW_HWNDNEXT)) {
                if (ClassIs(n, L"WorkerW")) { f.host = n; break; }
            }

            // 找不到空闲 WorkerW：退一步用图标宿主本身
            if (!f.host) f.host = f.defViewOwner;
            return f;
        }

        // 把窗口矩形从屏幕坐标换算到父窗口客户坐标
        void RepositionUnderParent(HWND hwnd, HWND parent) {
            RECT r{};
            if (!GetWindowRect(hwnd, &r)) return;

            POINT tl{ r.left, r.top };
            POINT br{ r.right, r.bottom };
            if (!ScreenToClient(parent, &tl)) return;
            if (!ScreenToClient(parent, &br)) return;

            const int w = br.x - tl.x;
            const int h = br.y - tl.y;
            if (w <= 0 || h <= 0) return;

            SetWindowPos(hwnd, nullptr, tl.x, tl.y, w, h,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }

        void AddNoActivateStyles(HWND hwnd) {
            LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            ex |= WS_EX_NOACTIVATE;    // 点它不抢前台焦点
            ex |= WS_EX_TOOLWINDOW;    // 不进 Alt-Tab、不显示在任务栏
            ex &= ~WS_EX_APPWINDOW;
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        }

        void RemoveNoActivateStyles(HWND hwnd) {
            LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            ex &= ~WS_EX_NOACTIVATE;
            // TOOLWINDOW 保留：这是浮层，本来也不该进 Alt-Tab
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        }

        // 把窗口从"子窗口"状态摘出来：还原 WS_POPUP、去掉 WS_CHILD
        void DetachFromParent(HWND hwnd) {
            if (!GetParent(hwnd)) return;
            RECT rc{};
            GetWindowRect(hwnd, &rc);
            SetParent(hwnd, nullptr);
            LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            style &= ~WS_CHILD;
            style |= WS_POPUP;
            SetWindowLongPtrW(hwnd, GWL_STYLE, style);
            SetWindowPos(hwnd, nullptr, rc.left, rc.top,
                         rc.right - rc.left, rc.bottom - rc.top,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }

        // 挂载前的状态快照，失败时用来回滚
        struct Snapshot {
            LONG_PTR style = 0;
            LONG_PTR exstyle = 0;
            HWND     parent = nullptr;
            RECT     rect{};
        };

        Snapshot TakeSnapshot(HWND hwnd) {
            Snapshot s;
            s.style   = GetWindowLongPtrW(hwnd, GWL_STYLE);
            s.exstyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            s.parent  = GetParent(hwnd);
            GetWindowRect(hwnd, &s.rect);
            return s;
        }

        void RestoreSnapshot(HWND hwnd, const Snapshot& s) {
            SetParent(hwnd, s.parent);
            SetWindowLongPtrW(hwnd, GWL_STYLE, s.style);
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, s.exstyle);
            SetWindowPos(hwnd, nullptr, s.rect.left, s.rect.top,
                         s.rect.right - s.rect.left, s.rect.bottom - s.rect.top,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }

        // 挂到桌面宿主上。成功返回 true。
        //
        // 注意 WS_CHILD：SetParent 到 WorkerW 时窗口必须带 WS_CHILD，否则挂载会失败。
        // 但也正因为变成子窗口，一旦挂错父窗口，窗口可能直接跑到看不见的地方，
        // 所以挂完必须校验一遍，位置跑偏就整体回滚。
        bool TryParentToDesktop(HWND hwnd, HWND host, const Snapshot& snap) {
            if (!host) return false;

            const RECT before = snap.rect;
            const int wantW = before.right - before.left;
            const int wantH = before.bottom - before.top;
            if (wantW <= 0 || wantH <= 0) return false;

            LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            style |= WS_CHILD;
            style &= ~WS_POPUP;
            SetWindowLongPtrW(hwnd, GWL_STYLE, style);

            SetParent(hwnd, host);
            if (GetParent(hwnd) != host) {
                RestoreSnapshot(hwnd, snap);
                return false;
            }

            AddNoActivateStyles(hwnd);
            RepositionUnderParent(hwnd, host);

            // 校验：换算后窗口应该还在屏幕上同一块区域
            RECT after{};
            if (!GetWindowRect(hwnd, &after)) { RestoreSnapshot(hwnd, snap); return false; }

            const int dx = std::abs((int)(after.left - before.left));
            const int dy = std::abs((int)(after.top - before.top));
            const int dw = std::abs((int)((after.right - after.left) - wantW));
            const int dh = std::abs((int)((after.bottom - after.top) - wantH));
            if (dx > 4 || dy > 4 || dw > 4 || dh > 4) {
                RestoreSnapshot(hwnd, snap);
                return false;
            }
            return true;
        }

    } // namespace

    ApplyResult Apply(HWND hwnd, Mode mode) {
        ApplyResult r;
        if (!hwnd) { r.detail = L"窗口句柄无效"; return r; }

        if (mode == Mode::TopMost) {
            MakeTopMost(hwnd);
            r.ok = true;
            r.applied = Mode::TopMost;
            r.detail = L"已设为置顶浮层";
            return r;
        }

        // ---- 桌面层 ----
        r = MakeDesktopLayer(hwnd);
        return r;
    }

    ApplyResult MakeDesktopLayer(HWND hwnd) {
        ApplyResult r;
        if (!hwnd) { r.detail = L"窗口句柄无效"; return r; }

        if (!IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_SHOWNOACTIVATE);

        // ================================================================
        // 为什么这里**故意不做 WorkerW 挂载**
        //
        // 原本的直觉是"挂到 Explorer 的 WorkerW 上就是真正的桌面层了"，
        // 但在本机（Windows 11 build 26200 / 25H2）实测 + 查证后发现这条路是坑：
        //
        //   1) 24H2 起拓扑变了：Progman 自己带 WS_EX_NOREDIRECTIONBITMAP，
        //      SHELLDLL_DefView 变成 Progman 的 WS_EX_LAYERED 子窗口，
        //      渲染壁纸的 WorkerW 也成了 Progman 的**子窗口**，不再是顶层兄弟。
        //      所以经典的"取下一个兄弟 WorkerW"探测在本机直接失效
        //      （实测 FindWindowEx(GetDesktopWindow(), progman, "WorkerW", NULL) == 0）。
        //   2) 给 Progman 发的 0x052C 在本机是**彻底的空操作**，却照样返回 1 报成功
        //      —— 无法用它判断成败，只能靠轮询，脆弱。
        //   3) 跨进程 SetParent 会**强制重置本进程的 DPI 感知**（微软文档明写），
        //      而我们是 Per-Monitor-V2 + Direct2D，重置会导致渲染与命中测试错位。
        //   4) Explorer 一重启，挂载全部失效，得靠 TaskbarCreated 消息重新挂。
        //
        // 而我们要的效果 —— "像本体收纳盒一样待在桌面上、普通窗口能盖住它、
        // 不抢焦点、不进 Alt-Tab" —— 用下面这套（Rainmeter 的做法）完全够，
        // 而且没有上面任何一条风险：
        //
        //   * WS_EX_NOACTIVATE + WS_EX_TOOLWINDOW  —— 不抢焦点、不进 Alt-Tab/任务栏
        //   * SetWindowPos(HWND_BOTTOM)            —— 压到 z 序最底
        //   * WM_WINDOWPOSCHANGING 里钉住不参与 z 序变更（见 ApplyNoZOrderPin）
        //   * WM_MOUSEACTIVATE 返回 MA_NOACTIVATE   —— 点它不会把前台切走
        //
        // 好处：父子关系不变 -> DPI 不变、Direct2D render target 不变、
        //       鼠标与 WM_PAINT 全正常、Explorer 重启也不受影响。
        // ================================================================

        const Found f = FindDesktopHost(/*spawnWorkerW=*/false);   // 只用于日志

        SinkToBottom(hwnd);
        ApplyNoZOrderPin(hwnd, true);

        r.ok = true;
        r.applied = Mode::Desktop;
        r.parent = nullptr;
        r.detail = L"桌面层模式：钉在 z 序最底 + 不抢焦点（普通窗口可覆盖）"
                 + std::wstring(f.defView ? L"；已探测到桌面图标宿主" : L"");
        return r;
    }

    void MakeTopMost(HWND hwnd) {
        if (!hwnd) return;

        // 先把父窗口摘掉（如果之前挂过桌面层）
        DetachFromParent(hwnd);

        // ★ 先解掉"不参与 z 序变更"的钉子。
        //
        // 桌面层模式会给窗口加一个标记，让 BoardWindow 的消息钩子在
        // WM_WINDOWPOSCHANGING 里强制塞 SWP_NOZORDER（长期钉死在最底下）。
        // 这个钉子不清掉，下面那句 SetWindowPos(HWND_TOPMOST) 会被加上
        // SWP_NOZORDER —— 等于告诉系统"别动我的 z 序"，于是 WS_EX_TOPMOST
        // 永远设不上。表现就是：点了 ◆ 切到"置顶浮层"，窗口却并没有浮上来，
        // 只是变成"不抢焦点但仍可能被盖住"。
        ApplyNoZOrderPin(hwnd, false);

        // 置顶浮层允许被激活（正常点击、打字），所以去掉 WS_EX_NOACTIVATE；
        // 但 **WS_EX_TOOLWINDOW 必须留着** —— 它才是决定"不进任务栏 / 不进 Alt-Tab"
        // 的那一位。
        //
        // 踩过的坑：原来这里只调 RemoveNoActivateStyles()，而 TOOLWINDOW 是
        // AddNoActivateStyles() 加的。如果程序**一开始就是置顶模式**（配置里
        // desktopLayer = false），AddNoActivateStyles 从没被调用过，TOOLWINDOW
        // 就一直是缺的 —— 于是任务栏里冒出一个本程序自己的图标
        //（用的还是 VinaUI 模板的 VΛ logo），看着像别人家的程序。
        // 这里显式把 TOOLWINDOW 补上，两种模式都不会再进任务栏。
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        ex &= ~WS_EX_NOACTIVATE;
        ex |= WS_EX_TOOLWINDOW;
        ex &= ~WS_EX_APPWINDOW;
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);

        // 关键：VinaUI 那套"在 WM_WINDOWPOSCHANGING 里改 hwndInsertAfter"
        // 只有窗口真的被 SetWindowPos 过才会触发。所以这里必须显式来一次。
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    void SinkToBottom(HWND hwnd) {
        if (!hwnd) return;

        // 先摘父窗口
        if (GetParent(hwnd)) {
            RECT r{};
            GetWindowRect(hwnd, &r);
            SetParent(hwnd, nullptr);
            SetWindowPos(hwnd, nullptr, r.left, r.top,
                         r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }

        AddNoActivateStyles(hwnd);
        SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    // ---- 长期钉住：不参与 z 序变更 ----
    //
    // 单次 SetWindowPos(HWND_BOTTOM) 只在那一次生效。之后任何一次 SetWindowPos /
    // ShowWindow / 别的程序的置顶操作都可能把它重新提上来。
    // Rainmeter 的做法是：在窗口的 WM_WINDOWPOSCHANGING 里给 WINDOWPOS 加上
    // SWP_NOZORDER，等于告诉系统"这次调整不要动我的 z 序"，长期钉死在底部。
    //
    // 这个开关存在窗口属性里，由 BoardWindow 的消息钩子读取。
    void ApplyNoZOrderPin(HWND hwnd, bool on) {
        if (!hwnd) return;
        if (on) SetPropW(hwnd, kNoZOrderPinProp, reinterpret_cast<HANDLE>(1));
        else    RemovePropW(hwnd, kNoZOrderPinProp);
    }

    bool IsNoZOrderPinned(HWND hwnd) {
        if (!hwnd) return false;
        return GetPropW(hwnd, kNoZOrderPinProp) != nullptr;
    }

    void Describe(HWND hwnd, std::wstring& out) {
        out.clear();
        if (!hwnd) { out = L"窗口句柄无效"; return; }

        auto line = [&out](const std::wstring& s) {
            out += s;
            out += L"\r\n";
        };

        const LONG_PTR style   = GetWindowLongPtrW(hwnd, GWL_STYLE);
        const LONG_PTR exstyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        RECT r{};
        GetWindowRect(hwnd, &r);

        line(L"[窗口] hwnd=" + std::to_wstring(reinterpret_cast<uintptr_t>(hwnd))
             + L"  矩形=" + std::to_wstring(r.left) + L"," + std::to_wstring(r.top)
             + L" " + std::to_wstring(r.right - r.left) + L"x" + std::to_wstring(r.bottom - r.top)
             + L"  可见=" + (IsWindowVisible(hwnd) ? L"是" : L"否"));

        wchar_t buf[256];
        swprintf_s(buf, L"[样式] style=0x%08lX  exstyle=0x%08lX", (unsigned long)style, (unsigned long)exstyle);
        line(buf);
        line(std::wstring(L"       WS_CHILD=") + ((style & WS_CHILD) ? L"是" : L"否")
             + L"  WS_POPUP=" + ((style & WS_POPUP) ? L"是" : L"否")
             + L"  WS_EX_TOPMOST=" + ((exstyle & WS_EX_TOPMOST) ? L"是" : L"否"));
        line(std::wstring(L"       WS_EX_NOACTIVATE=") + ((exstyle & WS_EX_NOACTIVATE) ? L"是" : L"否")
             + L"  WS_EX_TOOLWINDOW=" + ((exstyle & WS_EX_TOOLWINDOW) ? L"是" : L"否")
             + L"  WS_EX_LAYERED=" + ((exstyle & WS_EX_LAYERED) ? L"是" : L"否"));

        HWND parent = GetParent(hwnd);
        if (parent) {
            wchar_t cn[128]{};
            GetClassNameW(parent, cn, 128);
            RECT pr{};
            GetWindowRect(parent, &pr);
            line(L"[父窗口] hwnd=" + std::to_wstring(reinterpret_cast<uintptr_t>(parent))
                 + L"  class=" + cn
                 + L"  矩形=" + std::to_wstring(pr.left) + L"," + std::to_wstring(pr.top)
                 + L" " + std::to_wstring(pr.right - pr.left) + L"x" + std::to_wstring(pr.bottom - pr.top));
        } else {
            line(L"[父窗口] 无（顶层窗口）");
        }

        // 桌面宿主探查
        const Found f = FindDesktopHost(false);
        line(std::wstring(L"[桌面宿主] SHELLDLL_DefView=")
             + (f.defView ? std::to_wstring(reinterpret_cast<uintptr_t>(f.defView)) : L"未找到")
             + L"  宿主=" + (f.host ? std::to_wstring(reinterpret_cast<uintptr_t>(f.host)) : L"未找到"));
        line(std::wstring(L"[Progman] ")
             + (FindWindowW(L"Progman", nullptr) ? L"存在" : L"未找到"));

        // 窗口矩形四角与中心各自命中谁 —— 这一栏最能看出"是不是被别的窗口盖住"
        if (IsWindowVisible(hwnd)) {
            const POINT pts[5] = {
                { r.left + 8,     r.top + 8 },
                { r.right - 8,    r.top + 8 },
                { r.left + 8,     r.bottom - 8 },
                { r.right - 8,    r.bottom - 8 },
                { (r.left + r.right) / 2, (r.top + r.bottom) / 2 },
            };
            const wchar_t* names[5] = { L"左上", L"右上", L"左下", L"右下", L"中心" };
            for (int i = 0; i < 5; ++i) {
                HWND hit = WindowFromPoint(pts[i]);
                HWND root = hit ? GetAncestor(hit, GA_ROOT) : nullptr;
                wchar_t cn[128]{};
                DWORD pid = 0;
                if (root) {
                    GetClassNameW(root, cn, 128);
                    GetWindowThreadProcessId(root, &pid);
                }
                line(std::wstring(L"[命中] ") + names[i] + L"(" + std::to_wstring(pts[i].x)
                     + L"," + std::to_wstring(pts[i].y) + L") -> "
                     + (root ? (std::wstring(cn) + L" pid=" + std::to_wstring(pid))
                             : std::wstring(L"无"))
                     + (root == hwnd ? L"  <= 是本窗口" : L""));
            }
        }
    }

    void AppendLog(const std::wstring& dir, HWND hwnd, const std::wstring& note) {
        if (dir.empty()) return;
        const std::wstring path = dir + L"\\layer.log";

        // 只保留最近一段：超过 64KB 直接删掉重来，免得日志无限长大
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad) &&
            (fad.nFileSizeHigh > 0 || fad.nFileSizeLow > 64u * 1024u)) {
            DeleteFileW(path.c_str());
        }

        std::wstring text;
        Describe(hwnd, text);
        text += L"[动作] " + note + L"\r\n";
        text += L"------------------------------------------------------------\r\n";

        HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) {
            // 日志文件不存在就新建
            f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
        if (f == INVALID_HANDLE_VALUE) return;

        const int need = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(),
                                             nullptr, 0, nullptr, nullptr);
        if (need > 0) {
            std::string u(need, '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), u.data(), need, nullptr, nullptr);
            DWORD written = 0;
            WriteFile(f, u.data(), (DWORD)u.size(), &written, nullptr);
        }
        CloseHandle(f);
    }

    bool IsDesktopLayerAlive(HWND hwnd) {
        if (!hwnd || !IsWindow(hwnd)) return false;

        // 【为什么不用"找父窗口"判断】
        // 早期方案想往 WorkerW 上挂，所以这里写成"没有父窗口 = 没挂上 = 失效"。
        // 后来改成了 HWND_BOTTOM + 不抢焦点那一套（见 Apply 的注释），窗口**本来就没有父窗口**，
        // 于是这个函数恒返回 false —— 界面每次重绘攒够 300 次就白白重来一遍 ApplyLayerMode，
        // 写盘正常时表现为 layer.log 被反复追加。
        //
        // 现在的判据是"桌面层该有的样子还在不在"，任何一条不成立都值得重挂一次：
        //   * 不参与 z 序的钉子丢了（被别的 SetWindowPos 顶上来）
        //   * WS_EX_NOACTIVATE 丢了（打字结束后没还回来 -> 点它会抢焦点）
        //   * 被抬成了 WS_EX_TOPMOST（切过"置顶浮层"）
        if (!IsNoZOrderPinned(hwnd)) return false;

        const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (!(ex & WS_EX_NOACTIVATE))  return false;
        if (!(ex & WS_EX_TOOLWINDOW))  return false;
        if (ex & WS_EX_TOPMOST)        return false;

        // Explorer 重启后桌面宿主的窗口句柄会换一个；桌面整个不在时也算失效。
        if (!FindWindowW(L"Progman", nullptr) &&
            !FindWindowExW(GetDesktopWindow(), nullptr, L"SHELLDLL_DefView", nullptr)) {
            return false;
        }
        return true;
    }

} // namespace BoardLayer
