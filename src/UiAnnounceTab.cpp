#include "BoardPch.hpp"
// UiAnnounceTab.cpp - 公告页实现
#include "UiAnnounceTab.hpp"
#include "AnnounceFeed.hpp"
#include "Theme.hpp"

#include <algorithm>

using namespace BoardTheme;

namespace {

    constexpr int kRowHWithCat = 84;   // 带【分类】的行，两行文字
    constexpr int kRowHPlain   = 64;   // 没有分类的行
    constexpr int kFooterH     = 44;   // 底部按钮条
    constexpr int kStatusH     = 24;   // 状态行

    std::wstring RelativeOf(const std::wstring& date) {
        int64_t t = BoardModel::ParseDateToUnix(date);
        if (t <= 0) return L"";
        return BoardModel::FormatRelative(t, BoardModel::NowUnix());
    }

} // namespace

void UiAnnounceTab::Layout(int x, int y, int cx, int cy) {
    x_ = x; y_ = y; cx_ = cx; cy_ = cy;
}

int UiAnnounceTab::NewCount() const {
    if (!store_) return 0;
    return (int)store_->Data().unread.size();
}

bool UiAnnounceTab::Wheel(int x, int y, int notches) {
    return list_ && list_->Wheel(x, y, notches);
}

void UiAnnounceTab::RebuildRows() {
    if(store_ && cachedRevision_==store_->Revision() && cachedWidth_ == cx_ && cachedMinute_==BoardModel::NowUnix()/60)return;
    if(store_) {cachedRevision_=store_->Revision();cachedMinute_=BoardModel::NowUnix()/60;}
    cachedWidth_ = cx_;
    std::vector<AnnounceListCtl::Row> rows;
    if (!store_) return;

    const auto& unread = store_->Data().unread;
    rows.reserve(unread.size());

    const int64_t now = BoardModel::NowUnix();
    for (const auto& a : unread) {
        AnnounceListCtl::Row r;
        r.id = a.id;
        BoardModel::SplitCategory(a.title, r.category, r.title);
        r.metadata = a.date;
        for (const auto& part : {a.source, RelativeOf(a.date)}) {
            if (part.empty()) continue;
            if (!r.metadata.empty()) r.metadata += L" · ";
            r.metadata += part;
        }
        // "新到"= 首次抓到距今不到 24 小时
        r.isNew    = (a.firstSeen > 0) && (now - a.firstSeen < 24 * 3600);
        r.height   = r.category.empty() ? kRowHPlain : kRowHWithCat;
        // 预留滚动条和未读标记的位置，让长标题最多占两行。
        r.twoLines = BoardText::MeasureW(r.title, kFsBody, DWRITE_FONT_WEIGHT_SEMI_BOLD) > cx_ - 66;
        if (r.twoLines) r.height += 20;
        rows.push_back(std::move(r));
    }
    list_->SetRows2(std::move(rows));
}

void UiAnnounceTab::Paint(HWND hWnd, HRT hdc, D2DVertexUIPanel* panel) {
    if (!store_) return;

    RebuildRows();

    const int bodyY = y_;
    const int bodyH = cy_ - kFooterH - kStatusH - 6;   // 再留 6px，别让按钮条压住最后一张卡片

    // ---- 列表 ----
    list_->Set(x_ + 8, bodyY, cx_ - 16, bodyH);
    list_->SetAccent(accent_);
    list_->SetEmptyHint(L"公告已读完，可点「刷新」检查更新");
    list_->onOpen = [this](const std::wstring& id) { OpenAndMarkRead(id); };
    panel->Add(list_);

    // ---- 状态行 ----
    {
        const auto& d = store_->Data();
        std::wstring s;
        bool err = false;
        if (openFailed_) {
            s = L"链接未能打开，点击公告可重试";
            err = true;
        } else if(IsRefreshing()) {
            s=L"正在后台更新，仍可继续使用待办";
        } else if (store_->LastSaveFailed()) {
            // 写盘被拒（权限 / 只读 / 被杀软拦 / 沙箱），这时候"能不能抓到"已经不重要了：
            // 用户最需要知道的是"我现在做的事一件都存不下来"。
            s = L"\x26A0 改动无法保存（写盘被拒）· 重启后这些改动都会丢";
            err = true;
        } else if (d.lastFetchFailed) {
            s = L"\x26A0 " + (d.lastError.empty() ? std::wstring(L"抓取失败") : d.lastError);
            if (d.lastFetchOk > 0)
                s += L"  ·  缓存于 " + BoardModel::FormatTime(d.lastFetchOk);
            err = true;
        } else if (d.lastFetchOk > 0) {
            s = L"\x2713 已更新 " + BoardModel::FormatTime(d.lastFetchOk)
              + L"  ·  " + BoardModel::FormatRelative(d.lastFetchOk, BoardModel::NowUnix());
        } else {
            s = L"还没抓取过";
        }
        BoardText::Draw(hdc, s, (float)(x_ + 12), (float)(bodyY + bodyH + 3),
                        (float)(cx_ - 24), (float)kFsSmall, err ? kError : kOnSurfaceVariant);
    }

    // ---- 底部按钮条 ----
    {
        const int fy   = y_ + cy_ - kFooterH + 8;
        const int btnH = 28;
        const int gap  = 8;
        const int readAllW = 78;
        const int refreshW = 78;

        const int rx = x_ + cx_ - 10 - refreshW;
        const int ax = rx - gap - readAllW;

        if (NewCount() > 0) {
            btnReadAll_->Set(ax, fy, readAllW, btnH, L"全部已读",
                [this]() { MarkAllRead(); },
                kSurfaceContainerHigh, kFsSmall, kOnSurfaceVariant);
            panel->Add(btnReadAll_);
        }

        btnRefresh_->Set(rx, fy, refreshW, btnH, IsRefreshing() ? L"更新中…" : L"\u21BB 刷新",
            [this]() { RefreshNow(true); },
            kSurfaceContainer, 12, AccentInk(accent_));
        panel->Add(btnRefresh_);
    }
}

int UiAnnounceTab::RefreshNow(bool userInitiated) {
    if (userInitiated) openFailed_ = false;
    if(!store_ || pending_.valid())return 0;
    const auto sources=store_->Settings().sources;
    cancellation_=std::make_shared<AnnounceFeed::Cancellation>();
    const auto cancellation=cancellation_;
    pending_=std::async(std::launch::async,[sources,cancellation]() {
        Batch batch; int enabled=0;
        for(const auto& s:sources) {
            if(cancellation->Cancelled())break;
            if(!s.enabled || s.url.empty())continue;
            ++enabled;
            auto result=AnnounceFeed::FetchPage(s.url,s.name,BoardModel::kFetchPageLimit,15000,cancellation);
            if(result.ok) {
                batch.ok=true;
                for(auto& item:result.items)batch.items.push_back(std::move(item));
            } else if(batch.error.empty())batch.error=s.name+L"："+result.error;
        }
        if(!enabled)batch.error=L"没有启用任何公告源";
        return batch;
    });
    return 0;
}

bool UiAnnounceTab::PollRefresh() {
    if(!pending_.valid() || pending_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
    try {
        auto batch=pending_.get();
        if(batch.ok)store_->MergeFetched(batch.items,BoardModel::NowUnix());
        else store_->NoteFetchFailure(batch.error.empty()?L"公告更新失败":batch.error);
    } catch(...) {store_->NoteFetchFailure(L"公告更新未完成，请稍后重试");}
    store_->SaveData();return true;
}
void UiAnnounceTab::OpenAndMarkRead(const std::wstring& id) {
    if (!store_) return;

    std::wstring url;
    for (const auto& a : store_->Data().unread) {
        if (a.id == id) { url = a.link; break; }
    }
    openFailed_ = url.empty() || !onOpenUrl || !onOpenUrl(url);
    if (openFailed_) return;

    if (store_->MarkRead(id)) store_->SaveData();
}

void UiAnnounceTab::MarkAllRead() {
    if (!store_) return;
    if (store_->MarkAllRead() > 0) store_->SaveData();
}
