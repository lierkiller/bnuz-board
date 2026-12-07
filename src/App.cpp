// App.cpp - 程序入口（真正的 wWinMain 在这里）
//
// Pogget 公告栏 & 待办栏（PoggetBoard）
// 一个轻量伴侣程序：跟本体 Pogget 共用 VinaUI 渲染框架、同一套 .vina 数据格式、
// 同一套配色，但**不改动本体任何文件**。
//
// 命令行：
//   BNUZ公告待办.exe                  正常启动
//   BNUZ公告待办.exe --selftest       离线自检：只跑数据层 + 本地样例解析，不联网
//   BNUZ公告待办.exe --selftest-live  自检并真的抓一次教务部
#include "BoardVina.hpp"
#include "BoardWindow.hpp"
#include "BoardStore.hpp"
#include "AnnounceFeed.hpp"
#include "BoardModel.hpp"
#include "BoardResource.h"

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

// ---------------------------------------------------------------- 自检

namespace {

    void PrintW(const std::wstring& s) {
        if (s.empty()) return;
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        int need = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(),
                                       nullptr, 0, nullptr, nullptr);
        if (need <= 0) return;
        std::string u(need, '\0');
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), u.data(), need, nullptr, nullptr);
        DWORD written = 0;
        WriteFile(h, u.data(), (DWORD)u.size(), &written, nullptr);
    }

    void PrintLine(const std::wstring& s) { PrintW(s + L"\r\n"); }

    // 清掉未读公告，让自检可重复（否则第二次跑就是 0 条）
    void ResetUnread(BoardStore& store) {
        store.MarkAllRead();
        store.SaveData();
    }

    // VinaStorage 会往 std::wcout/std::wcerr 打进度信息
    //（"File ... does not exist. Creating new storage." 这类）。自检输出要干净，
    // 这里把这两个流临时接到一个空缓冲区。
    struct MuteVinaStorageLog {
        std::wstreambuf* oldOut = nullptr;
        std::wstreambuf* oldErr = nullptr;
        std::wstringstream sink;
        MuteVinaStorageLog() {
            oldOut = std::wcout.rdbuf(sink.rdbuf());
            oldErr = std::wcerr.rdbuf(sink.rdbuf());
        }
        ~MuteVinaStorageLog() {
            std::wcout.rdbuf(oldOut);
            std::wcerr.rdbuf(oldErr);
        }
    };

    // 样例文件路径：先看当前目录，再看 exe 所在目录往上找 tests/
    std::wstring FindFixturePath() {
        const wchar_t* rel = L"tests\\sample-tzgg.html";
        if (GetFileAttributesW(rel) != INVALID_FILE_ATTRIBUTES) return rel;

        wchar_t exePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring dir(exePath);
        const size_t slash = dir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) dir = dir.substr(0, slash);

        // exe 在 <项目>/x64/Release/，样例在 <项目>/tests/
        const std::wstring candidates[] = {
            dir + L"\\..\\..\\" + rel,
            dir + L"\\..\\..\\..\\" + rel,
            dir + L"\\" + rel,
        };
        for (const auto& c : candidates)
            if (GetFileAttributesW(c.c_str()) != INVALID_FILE_ATTRIBUTES) return c;
        return L"";
    }

    // 数据层回归：待办增/勾/删 + 保存 + 重新载入，验证读写闭环
    int RunStoreTest() {
        MuteVinaStorageLog mute;
        SetConsoleOutputCP(CP_UTF8);
        PrintLine(L"=== PoggetBoard 数据层回归 ===");
        PrintLine(L"");

        int fail = 0;
        auto check = [&](bool ok, const std::wstring& what) {
            PrintLine(std::wstring(ok ? L"  [v] " : L"  [x] ") + what);
            if (!ok) ++fail;
        };

        BoardStore a;
        if (!a.Load()) { PrintLine(L"[x] 载入失败：" + a.LastError()); return 2; }

        const size_t unreadBefore = a.Data().unread.size();
        PrintLine(L"  起始：未读 " + std::to_wstring(unreadBefore)
                  + L" 条，待办 " + std::to_wstring(a.Data().todos.size()) + L" 条");

        // 基线：用户可能本来就有待办，所有断言都用"基线 + N"的相对值，
        // 免得自检在真实数据上误报（踩过：断言写死 2 条，用户有 2 条时全红）
        const size_t base = a.Data().todos.size();

        // ---- 1. 添加 ----
        const std::wstring id1 = a.AddTodo(L"买猫粮");
        const std::wstring id2 = a.AddTodo(L"读完《容器化实践》第 3 章");
        const std::wstring id3 = a.AddTodo(L"   ");   // 纯空白应被拒绝
        check(!id1.empty(), L"添加待办 1");
        check(!id2.empty(), L"添加待办 2");
        check(id3.empty(),  L"纯空白待办被拒绝");
        check(a.Data().todos.size() == base + 2,
              L"待办数 = 基线 " + std::to_wstring(base) + L" + 2，实际 "
              + std::to_wstring(a.Data().todos.size()));

        // ---- 2. 勾选 ----
        check(a.ToggleTodo(id2), L"勾选待办 2");
        check(a.SaveData(),      L"保存");

        // ---- 3. 重新载入（模拟重启）----
        {
            BoardStore b;
            if (!b.Load()) { PrintLine(L"[x] 重新载入失败：" + b.LastError()); return 2; }
            check(b.Data().todos.size() == base + 2,
                  L"重启后待办数仍为 基线+" + std::to_wstring(2) + L"，实际 "
                  + std::to_wstring(b.Data().todos.size()));
            check(b.Data().unread.size() == unreadBefore,
                  L"重启后未读公告仍为 " + std::to_wstring(unreadBefore) + L" 条");

            // 找到 id2，确认 done 状态被持久化
            bool found = false, doneOk = false, textOk = false;
            for (const auto& t2 : b.Data().todos) {
                if (t2.id == id2) {
                    found = true;
                    doneOk = t2.done;
                    textOk = (t2.text == L"读完《容器化实践》第 3 章");
                }
            }
            check(found,  L"重启后能按 id 找到待办 2");
            check(doneOk, L"重启后完成状态被保留");
            check(textOk, L"重启后中文文本无损");

            // ---- 4. 从 b 删除，验证删除也能持久化 ----
            check(b.RemoveTodo(id1), L"删除待办 1");
            check(b.SaveData(),      L"保存删除结果");

            BoardStore c;
            if (!c.Load()) { PrintLine(L"[x] 第三次载入失败"); return 2; }
            check(c.Data().todos.size() == base + 1,
                  L"删除后重启仍为 基线+1，实际 " + std::to_wstring(c.Data().todos.size()));
            bool stillHas1 = false;
            for (const auto& t3 : c.Data().todos) if (t3.id == id1) stillHas1 = true;
            check(!stillHas1, L"被删的那条确实没了");

            // 清理：只删测试自己加的那条，别动用户原有的待办
            c.RemoveTodo(id2);
            c.SaveData();

            BoardStore d;
            d.Load();
            check(d.Data().todos.size() == base,
                  L"清理完成，回到基线 " + std::to_wstring(base)
                  + L"，实际 " + std::to_wstring(d.Data().todos.size()));
        }

        PrintLine(L"");
        if (fail == 0) PrintLine(L"=== 全部通过 ===");
        else           PrintLine(L"=== 失败 " + std::to_wstring(fail) + L" 项 ===");
        return fail == 0 ? 0 : 1;
    }
    int RunSelfTest(bool live, bool resetFirst) {
        MuteVinaStorageLog mute;   // 拦掉 VinaStorage 的进度输出
        SetConsoleOutputCP(CP_UTF8);
        PrintLine(L"=== PoggetBoard 自检 ===");
        PrintLine(L"");

        // 1) 数据层
        BoardStore store;
        if (!store.Load()) {
            PrintLine(L"[x] 数据层加载失败：" + store.LastError());
            return 2;
        }
        PrintLine(L"[v] 数据目录 : " + store.Dir());
        PrintLine(L"    设置文件 : " + store.SettingsPath());
        PrintLine(L"    数据文件 : " + store.DataPath());
        PrintLine(L"    抓取间隔 : " + std::to_wstring(store.Settings().refreshSec) + L" 秒（"
                  + std::to_wstring(store.Settings().refreshSec / 3600) + L" 小时）");
        PrintLine(L"    公告源   : " + std::to_wstring(store.Settings().sources.size()) + L" 个");
        for (const auto& s : store.Settings().sources) {
            PrintLine(L"      - [" + std::wstring(s.enabled ? L"启用" : L"停用") + L"] "
                      + s.name + L"  " + s.url);
        }
        if (!store.LastError().empty()) PrintLine(L"    DBG      : " + store.LastError());
        PrintLine(L"    未读公告 : " + std::to_wstring(store.Data().unread.size()) + L" 条");
        PrintLine(L"    待办     : " + std::to_wstring(store.Data().todos.size()) + L" 条");
        PrintLine(L"");

        if (resetFirst) {
            size_t n = store.Data().unread.size();
            ResetUnread(store);
            PrintLine(L"[*] 已清空未读（" + std::to_wstring(n) + L" 条 -> 0），方便复现首抓");
            PrintLine(L"");
        }

        // 2) 本地样例解析（tests/sample-tzgg.html，真实页面存档）
        std::vector<BoardModel::AnnounceItem> items;
        {
            const std::wstring fixture = FindFixturePath();
            HANDLE f = fixture.empty() ? INVALID_HANDLE_VALUE
                                       : CreateFileW(fixture.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                                     nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD sz = GetFileSize(f, nullptr);
                std::string buf(sz, '\0');
                DWORD rd = 0;
                ReadFile(f, buf.data(), sz, &rd, nullptr);
                CloseHandle(f);
                buf.resize(rd);
                items = AnnounceFeed::ParseListHtml(
                    buf, L"https://jwb.bnuzh.edu.cn/tzgg/index.htm", L"教务部", 20);
                PrintLine(L"[v] 本地样例解析：" + std::to_wstring(items.size()) + L" 条");
                PrintLine(L"    样例文件：" + fixture);
            } else {
                PrintLine(L"[!] 找不到本地样例 tests/sample-tzgg.html，跳过解析自检");
            }
        }

        // 3) 联网抓取（走配置文件里的源，这样才真正测到配置 + 降级路径）
        if (live) {
            PrintLine(L"");
            std::wstring url, name;
            for (const auto& s : store.Settings().sources) {
                if (s.enabled && !s.url.empty()) { url = s.url; name = s.name; break; }
            }
            if (url.empty()) {
                PrintLine(L"[x] 配置里没有启用的公告源");
                return 3;
            }
            PrintLine(L"[*] 联网抓取「" + name + L"」 " + url);
            auto r = AnnounceFeed::FetchPage(url, name, 20, 20000);
            if (r.ok) {
                PrintLine(L"[v] 抓取成功，HTTP " + std::to_wstring(r.httpStatus)
                          + L"，解析出 " + std::to_wstring(r.items.size()) + L" 条");
                items = r.items;

                int added = store.MergeFetched(items, BoardModel::NowUnix());
                PrintLine(L"[v] 合并进未读：新增 " + std::to_wstring(added) + L" 条，"
                          L"当前未读 " + std::to_wstring(store.Data().unread.size()) + L" 条");
                if (!store.SaveData()) PrintLine(L"[x] 保存失败：" + store.LastError());
                else                   PrintLine(L"[v] 已写盘 " + store.DataPath());
            } else {
                PrintLine(L"[x] 抓取失败：" + r.error
                          + L"（HTTP " + std::to_wstring(r.httpStatus) + L"）");
                PrintLine(L"    提示：教务部是校内地址，出了校园网/断开 VPN 抓不到属于正常现象。");
                // 断网降级验证：确认缓存没被清掉
                PrintLine(L"[*] 断网降级检查：未读缓存仍有 "
                          + std::to_wstring(store.Data().unread.size()) + L" 条"
                          + (store.Data().unread.empty() ? L"（本来就空，正常）" : L"（已保留，符合预期）"));
                store.NoteFetchFailure(r.error);
                store.SaveData();
                PrintLine(L"[v] 已把失败原因写进 Data.vina，界面上会显示离线徽标");
            }
        }

        // 4) 打印样本
        if (!items.empty()) {
            PrintLine(L"");
            PrintLine(L"--- 解析结果前 8 条 ---");
            int n = 0;
            for (const auto& it : items) {
                if (n++ >= 8) break;
                std::wstring cat, title;
                BoardModel::SplitCategory(it.title, cat, title);
                PrintLine(L"  " + it.date + L"  [" + cat + L"] " + title);
                PrintLine(L"      id = " + it.id);
                PrintLine(L"      " + it.link);
            }
        }

        PrintLine(L"");
        PrintLine(L"=== 自检结束 ===");
        return 0;
    }

} // namespace

// ---------------------------------------------------------------- 入口

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
                      _In_opt_ HINSTANCE hPrevInstance,
                      _In_ LPWSTR lpCmdLine,
                      _In_ int nCmdShow) {
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(nCmdShow);

    const std::wstring cmd = lpCmdLine ? lpCmdLine : L"";

    if (cmd.find(L"--selftest-store") != std::wstring::npos)
        return RunStoreTest();
    if (cmd.find(L"--selftest-live") != std::wstring::npos)
        return RunSelfTest(true, cmd.find(L"--reset") != std::wstring::npos);
    if (cmd.find(L"--selftest") != std::wstring::npos)
        return RunSelfTest(false, false);

    // ---------------- 正常启动 ----------------

    // 单实例锁。
    //
    // 【为什么必须有】待办和"已读"都只活在内存里，退出/改动时才整体写回 Data.vina。
    // 两个实例同时开着，就是两份互不相干的内存副本 + 一个文件，**谁后保存谁覆盖** ——
    // 后开的那个（内存里还没有旧数据）一保存，先开的那份待办就整批没了。
    // 实测过：双击两次图标真的会起两个窗口，然后数据就少一半。
    //
    // 已经有一个在跑时不报错、不弹窗，直接把那个窗口叫到前面来，然后自己退出。
    wchar_t isolatedDir[32768]{};
    const bool isolated=GetEnvironmentVariableW(L"POGGET_BOARD_DATA_DIR",isolatedDir,32768)>0;
    const std::wstring lockName=isolated?L"Local\\PoggetBoard.Test."+BoardModel::StableIdFromLink(isolatedDir):L"Local\\PoggetBoard.SingleInstance";
    HANDLE once = CreateMutexW(nullptr, TRUE, lockName.c_str());
    if (once && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND prev = FindWindowW(kBoardWindowClass, nullptr)) {
            PostMessageW(prev, kMsgShowYourself, 0, 0);
        }
        CloseHandle(once);
        return 0;
    }
    // 锁故意不释放：句柄随进程一起消失，这样"进程没了锁就没了"。

    InitGlobalD2D();
    VuiColorSystemInit();
    gScale = GetScreenScale();

    // 这里**故意不装载 Font Awesome**。
    // 两个实测结论：
    //   1) AddFontMemResourceEx 装的字体 DirectWrite 往往枚举不到，图标会渲染成方框；
    //   2) 更麻烦的是它会干扰 DirectWrite 的字体回退，连中英文混排的字符间距都变怪。
    // 所以界面上的所有图标都用 Segoe UI 里一定有的 Unicode 字符
    //（✓ ✕ ↻ ＋ ◆ ▣），零字体依赖、零分发负担。

    static BoardStore store;
    if (!store.Load()) {
        MessageBoxW(nullptr, store.LastError().c_str(), L"BNUZ公告待办启动失败", MB_ICONERROR);
        return 1;
    }

    static BoardWindow window;
    if (!window.Init(&store, hInstance)) {
        MessageBoxW(nullptr, L"窗口初始化失败。", L"BNUZ公告待办", MB_ICONERROR);
        return 1;
    }

    return window.Run();
}
