// BoardModel.hpp - PoggetBoard 数据模型
//
// 纯数据 + 纯函数，不依赖 VinaUI / VinaStorage，方便单独推理和测试。
#pragma once

#include "BoardPch.hpp"
#include "BoardQuota.hpp"
#include <string>
#include <vector>
#include <cstdint>

namespace BoardModel {

    // ---------------------------------------------------------------- 公告

    struct AnnounceItem {
        std::wstring id;        // 稳定 ID（取自链接文件名，页面改版也不变）
        std::wstring title;     // 原始标题（含【分类】前缀）
        std::wstring link;      // 绝对 URL
        std::wstring date;      // YYYY-MM-DD
        std::wstring source;    // 来源显示名
        int64_t      firstSeen = 0; // 首次抓到的 Unix 秒
    };

    // 公告源。目前只启用教务部一条，留成列表是为了以后加第二个网站不用改结构。
    struct AnnounceSource {
        std::wstring name;      // 显示名，如 L"教务部"
        std::wstring url;       // 列表页 URL
        bool         enabled = true;
    };

    // ---------------------------------------------------------------- 待办

    struct TodoItem {
        std::wstring id;
        std::wstring text;
        bool         done = false;
        int64_t      created = 0;
        int64_t      doneAt = 0;
        std::wstring dueDate;           // YYYY-MM-DD；空串表示未安排，兼容旧数据
        int          dueMinute = -1;    // 0~1439；-1 表示全天
    };

    // ---------------------------------------------------------------- 设置

    struct BoardSettings {
        std::vector<AnnounceSource> sources;
        int  refreshSec     = 6 * 3600;  // 抓取间隔，默认 6 小时（主人指定）
        int  windowW        = 440;       // 逻辑像素（会乘 gScale）
        int  windowH        = 620;
        int  windowX        = -1;        // -1 = 首次居中
        int  windowY        = -1;
        int  lastTab        = 0;         // 0=公告 1=待办
        bool showRead       = false;     // 公告页是否展开"已读"
        // 窗口层次：true = 待在桌面层（跟本体收纳盒一致，普通窗口能盖住它）
        //           false = 普通置顶浮层
        bool desktopLayer   = true;
        bool autoStart      = false;
        // 窗口不透明度，百分比 40~100。
        // 100 = 完全不透明（这时会摘掉 WS_EX_LAYERED，少一层 DWM 合成开销）；
        // 92 = 默认，能透出一点桌面壁纸，文字仍然清楚。
        int  opacity        = 88;
        std::wstring accent = L"#0B57D0";// 强调色（M3 Google 蓝）
        std::wstring hotkey = L"Ctrl+Alt+B";
        bool edgeHide = true;
        int todoView = 0;               // 0 清单、1 时间线、2 月历
        bool showCompleted = false;
        std::vector<BoardQuota::Timer> quotas;
        std::wstring quotaGreen = L"#1E8E3E";
        std::wstring quotaAmber = L"#F9AB00";
        std::wstring quotaRed   = L"#D93025";
        int styleVersion = 2;           // 1 = 旧版粉色；2 = Google 浅色 + 额度条

        BoardQuota::Palette QuotaPalette() const;

        // 首次运行时填入的内置源（已实测可用，见 README）
        static BoardSettings Defaults();
    };

    struct BoardData {
        std::vector<AnnounceItem> unread;   // 只持久化"还没读"的
        std::vector<std::wstring> seen;     // 见过的 ID 环形表，用于去重（限长）
        std::vector<TodoItem>     todos;
        int64_t lastFetchOk   = 0;          // 上次成功抓取时刻
        int64_t lastFetchTry  = 0;          // 上次尝试时刻
        bool    lastFetchFailed = false;
        std::wstring lastError;             // 失败原因（给人看的短句）
    };

    // seen 表上限：超过就丢最旧的，保证 .vina 不无限膨胀
    constexpr size_t kSeenCap       = 400;
    // 单次抓取最多接收多少条（只取列表第 1 页，20 条足够）
    constexpr int    kFetchPageLimit = 20;

    // ---------------------------------------------------------------- 工具

    int64_t NowUnix();

    // Unix 秒 -> L"2026-10-02 10:32"
    std::wstring FormatTime(int64_t unixSec);
    // Unix 秒 -> L"2 天前" / L"3 小时前" / L"刚刚"
    std::wstring FormatRelative(int64_t unixSec, int64_t nowSec);
    // L"2026-09-24" -> Unix 秒（当地时区 0 点）；解析失败返回 0
    int64_t ParseDateToUnix(const std::wstring& yyyy_mm_dd);

    // 从链接取稳定 ID：Url 末段去掉扩展名；取不到就退化成 FNV-1a 哈希
    std::wstring StableIdFromLink(const std::wstring& link);

    // 把 URL 解析成绝对地址（支持 ../ 和相对路径）
    std::wstring ResolveUrl(const std::wstring& base, const std::wstring& href);

    // 标题里的 【分类】 前缀拆出来，没有前缀则 category 为空
    void SplitCategory(const std::wstring& raw, std::wstring& category, std::wstring& title);

    // 去掉首尾空白 + 折叠内部连续空白 + 解 HTML 实体（&amp; &quot; &#39; &nbsp; 等）
    std::wstring NormalizeText(const std::wstring& in);

    // 按显示宽度截断，超出加省略号（本体图标标签也是这个做法）
    std::wstring Ellipsize(const std::wstring& in, size_t maxChars);

    // "#EB9B91" -> COLORREF；失败返回 def
    unsigned long ParseHexColor(const std::wstring& hex, unsigned long def);
    std::wstring  ToHexColor(unsigned long color);

    std::wstring NewId(const wchar_t* prefix);

} // namespace BoardModel
