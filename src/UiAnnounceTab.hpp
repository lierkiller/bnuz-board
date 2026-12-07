// UiAnnounceTab.hpp - 公告页
#pragma once

#include "BoardPch.hpp"
#include "BoardStore.hpp"
#include "BoardControls.hpp"
#include "AnnounceFeed.hpp"

#include <memory>
#include <string>
#include <future>

class AnnounceListCtl;

class UiAnnounceTab {
public:
    ~UiAnnounceTab() {if(cancellation_)cancellation_->Cancel();}
    // 需要在窗口尺寸变化时调用
    void Layout(int x, int y, int cx, int cy);

    // 每帧绘制。panel 的 Set() 已由外层调用。
    void Paint(HWND hWnd, HRT hdc, D2DVertexUIPanel* panel);

    // 数据源
    void SetStore(BoardStore* store) { store_ = store; }
    void SetAccent(unsigned long c) { accent_ = c; }

    // 后台抓取，定时在主线程合并；网络慢时窗口仍然可以交互。
    int RefreshNow(bool userInitiated);
    bool IsRefreshing() const { return pending_.valid(); }
    bool PollRefresh();

    // 上次抓取之后新到的条数（用于页签角标）
    int NewCount() const;

    // 打开某条公告（默认浏览器）+ 标记已读
    void OpenAndMarkRead(const std::wstring& id);
    void MarkAllRead();

    // 滚轮：x/y 是客户区坐标，notches > 0 = 向上滚。
    // 返回 true 表示这一下被列表消费了（调用方负责触发重绘）。
    bool Wheel(int x, int y, int notches);

    // 由窗口把"打开外链"的能力注入进来（避免这里直接依赖 shellapi）
    std::function<bool(const std::wstring& url)> onOpenUrl;

private:
    void RebuildRows();

    BoardStore* store_ = nullptr;
    std::shared_ptr<AnnounceListCtl> list_ = std::make_shared<AnnounceListCtl>();
    std::shared_ptr<VinaText>        hint_ = std::make_shared<VinaText>();
    std::shared_ptr<VinaButton>      btnRefresh_ = std::make_shared<BoardButton>();
    std::shared_ptr<VinaButton>      btnReadAll_ = std::make_shared<BoardButton>();

    unsigned long accent_ = BoardTheme::kAccent;
    int x_ = 0, y_ = 0, cx_ = 0, cy_ = 0;
    int footerH_ = 34;
    int statusH_ = 26;
    std::wstring statusText_;
    bool statusIsError_ = false;

    // 页面里显示的行快照（用于绘制）
    bool openFailed_ = false;
    struct Batch { std::vector<BoardModel::AnnounceItem> items;std::wstring error;bool ok=false; };
    std::future<Batch> pending_;
    uint64_t cachedRevision_=UINT64_MAX;
    int64_t cachedMinute_=-1;
    int cachedWidth_ = -1;
    std::shared_ptr<AnnounceFeed::Cancellation> cancellation_;
};
