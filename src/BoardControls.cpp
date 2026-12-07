#include "BoardPch.hpp"
// BoardControls.cpp - 自绘列表控件实现
#include "BoardControls.hpp"
#include "BoardModel.hpp"
#include "BoardText.hpp"
#include "LegacyUtils.hpp"

#include <algorithm>

using namespace BoardTheme;

void BoardButton::CreateCtl(HWND, HRT rt) {
    if (!Isvalid) return;
    const float tint = IsPushed ? kStatePressed : (IsHoverd ? kStateHover : 0.0f);
    const bool isDarkFill = (GetRValue(Clr) + GetGValue(Clr) + GetBValue(Clr)) < 360;
    const auto fill = Blend(Clr, isDarkFill ? kSurface : kOnSurface, tint);
    const float rad = cy / 2.0f;
    D2DDrawRoundRect(rt, x, y, cx, cy, fill, rad, 1.0f);
    BoardText::Draw(rt, txt, x + 4, y + (cy - txtsz) / 2 - 1, cx - 8,
                    txtsz, txtClr, 1, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
}

void BoardEdit::CreateCtl(HWND, HRT rt) {
    if (!rt || bw_ <= 0 || bh_ <= 0) return;
    const bool focused = GetFocusFlag();
    const std::wstring cur = GetText();
    const float rad = bh_ / 2.0f;
    D2DDrawRoundRect(rt, (float)bx_, (float)by_, (float)bw_, (float)bh_, bg_, rad, 1.0f);
    if (focused) {
        D2DDrawRoundRect(rt, (float)bx_ + 1.0f, (float)by_ + 1.0f, (float)bw_ - 2.0f, (float)bh_ - 2.0f,
                         bg_, rad - 1.0f, 0.0f, 2.0f, focusAccent_, 1.0f);
    }
    const float pad = 14.0f;
    const float avail = (std::max)(8.0f, (float)bw_ - pad * 2.0f);
    const float ty = (float)by_ + ((float)bh_ - fs_) / 2.0f - 1.0f;
    if (cur.empty()) {
        BoardText::Draw(rt, placeholder_, (float)bx_ + pad, ty, avail, fs_, kOnSurfaceVariant, 0.72f);
    } else {
        BoardText::Draw(rt, cur, (float)bx_ + pad, ty, avail, fs_, fg_, 1.0f);
    }
    if (focused) {
        const float tw = (std::min)(avail, BoardText::MeasureW(cur, (int)fs_));
        D2DDrawSolidRect(rt, (float)bx_ + pad + tw + 1.0f, (float)by_ + 8.0f, 1.5f, (float)bh_ - 16.0f, focusAccent_, 0.95f);
    }
}

namespace {


    constexpr int kRowPadX    = 14;
    constexpr int kRowPadY    = 8;
    constexpr int kCategoryH  = 16;
    constexpr int kScrollBarW = 4;

    // M3 无描边卡片：靠底色差分层，悬停叠加 8% onSurface
    void DrawCard(HRT hdc, float x, float y, float w, float h, unsigned long fill, bool hover) {
        const auto c = hover ? Blend(kSurface, kOnSurface, kStateHover) : fill;
        D2DDrawRoundRect(hdc, x, y, w, h, c, (float)kCardRad, 1.0f);
    }

    // 分类 tonal chip
    void DrawCategoryPill(HRT hdc, float x, float y, const std::wstring& text, unsigned long accent) {
        float w = BoardText::MeasureW(text, kFsSmall, DWRITE_FONT_WEIGHT_SEMI_BOLD) + 16.0f;
        float h = 18.0f;
        const COLORREF bg = (accent == kPrimary) ? kPrimaryContainer : Blend(kSurface, accent, 0.16f);
        const COLORREF fg = (accent == kPrimary) ? kOnPrimaryContainer : AccentInk(accent);
        D2DDrawRoundRect(hdc, x, y, w, h, bg, h / 2.0f, 1.0f);
        BoardText::Draw(hdc, text, x + 8.0f, y + 2.0f, w - 16.0f, (float)kFsSmall, fg,
                        1.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
    }

    // 细滚动条（本体列表也是这种细条）
    void DrawScrollBar(HRT hdc, float listX, float listW, float listY, float listH,
                       float contentH, float scroll) {
        if (contentH <= listH + 1.0f) return;
        float ratio = listH / contentH;
        float barH  = (std::max)(24.0f, listH * ratio);
        float maxScroll = contentH - listH;
        float t = (maxScroll > 0.0f) ? (scroll / maxScroll) : 0.0f;
        t = (std::min)(1.0f, (std::max)(0.0f, t));
        float barY = listY + t * (listH - barH);
        float barX = listX + listW - (float)kScrollBarW - 2.0f;
        D2DDrawRoundRect(hdc, barX, barY, (float)kScrollBarW, barH,
                         kTextSecondary, (float)kScrollBarW / 2.0f, 0.45f);
    }


    // 空列表提示：手动画两行，避免依赖 D2D 的换行行为
    void DrawHint(HRT hdc, const std::wstring& text, float lx, float ly, float lw, float lh) {
        if (text.empty()) return;
        BoardText::Draw(hdc, text, lx + 8, ly + lh / 2 - 10, lw - 16,
                        (float)kFsBody, kTextMuted, 1, DWRITE_FONT_WEIGHT_NORMAL, true);
    }


} // namespace

// ================================================================ 公告列表

void AnnounceListCtl::Paint(HRT hdc) {
    const float listX = (float)x;
    const float listY = (float)y;
    const float listW = (float)cx;
    const float listH = (float)cy;

    // 裁剪到列表矩形：滚动的半行不许画到列表外面去（否则会盖住页签栏/状态行）
    ListClip clip(hdc, listX, listY, listW, listH);

    if (rowsData_.empty()) {
        DrawHint(hdc, emptyHint_, listX, listY, listW, listH);
        return;
    }

    const float contentH = ContentHeight();
    const bool  needBar  = contentH > listH;
    const float rw       = listW - 4.0f - (needBar ? (float)kScrollBarW + 6.0f : 0.0f);
    const int   first    = RowAt(scroll_ - contentTop_);

    for (int i = first; i < (int)rowsData_.size(); ++i) {
        // RowTop 返回的是控件本地 Y，这里统一加上 listY 变成窗口坐标再画
        const float ry   = listY + RowTop(i);
        const float rowH = (float)rows_[i];
        if (ry > listY + listH) break;
        if (ry + rowH < listY) continue;

        const Row& r = rowsData_[i];
        const float rx = listX + 2.0f;

        const bool hover = (hoverIndex_ == i);
        DrawCard(hdc, rx, ry, rw, rowH - 6.0f, hover ? kCardBgHover : kCardBg, hover);

        const float tx    = rx + kRowPadX;
        float       ty    = ry + kRowPadY;
        const float avail = rw - kRowPadX * 2 - 12.0f;   // 右边留出"新到"小圆点的位置

        if (!r.category.empty()) {
            DrawCategoryPill(hdc, tx, ty, r.category, accent_);
            ty += kCategoryH + 7.0f;
        }

        const std::wstring& title = r.title;
        BoardText::Draw(hdc, title, tx, ty, avail, (float)kFsBody, kOnSurface,
                        1.0f, DWRITE_FONT_WEIGHT_MEDIUM, false, r.twoLines);

        BoardText::Draw(hdc, r.metadata, tx, ty + (r.twoLines ? 43.0f : 23.0f), avail, 12.0f, kOnSurfaceVariant);

        if (r.isNew) {
            D2DDrawRoundRect(hdc, rx + rw - 16.0f, ry + 12.0f, 8.0f, 8.0f, accent_, 4.0f, 1.0f);
        }
    }

    DrawScrollBar(hdc, listX, listW, listY, listH, contentH, scroll_);
}

bool AnnounceListCtl::HitTestRow(float localY, int& rowIndex) const {
    rowIndex = RowAt(localY);
    return localY >= 0 && rowIndex < static_cast<int>(rows_.size());
}

void AnnounceListCtl::OnRowClick(int rowIndex, float localX) {
    (void)localX;
    if (rowIndex < 0 || rowIndex >= (int)rowsData_.size()) return;
    if (onOpen) onOpen(rowsData_[rowIndex].id);
    Refresh(hWnd_);
}

void AnnounceListCtl::OnHoverMove(float localX, float localY) {
    (void)localX;
    int idx = -1;
    const int prev = hoverIndex_;
    hoverIndex_ = -1;
    if (HitTestRow(localY, idx)) hoverIndex_ = idx;
    if (prev != hoverIndex_) Refresh(hWnd_);
}

// ================================================================ 待办列表

void TodoListCtl::Paint(HRT hdc) {
    const float listX = (float)x;
    const float listY = (float)y;
    const float listW = (float)cx;
    const float listH = (float)cy;

    // 同公告列表：裁剪到列表矩形，滚动的半行不许压到页签栏/状态行上
    ListClip clip(hdc, listX, listY, listW, listH);

    if (rowsData_.empty()) {
        DrawHint(hdc, emptyHint_, listX, listY, listW, listH);
        return;
    }

    rowH_ = rows_[0];

    const float contentH = ContentHeight();
    const bool  needBar  = contentH > listH;
    const float rw       = listW - 4.0f - (needBar ? (float)kScrollBarW + 6.0f : 0.0f);
    const int   first    = RowAt(scroll_ - contentTop_);

    for (int i = first; i < (int)rowsData_.size(); ++i) {
        // 同上：本地 Y + listY 才是窗口坐标
        const float ry   = listY + RowTop(i);
        const float rowH = (float)rows_[i];
        if (ry > listY + listH) break;
        if (ry + rowH < listY) continue;

        const Row& r = rowsData_[i];
        const float rx = listX + 2.0f;
        const float rh = rowH - 6.0f;
        if(r.header) {
            BoardText::Draw(hdc,r.text,rx+8,ry+6,rw-16,13,r.subColor,1.0f,DWRITE_FONT_WEIGHT_SEMI_BOLD);
            continue;
        }

        const bool hover = (hoverRow_ == r.id);
        DrawCard(hdc, rx, ry, rw, rh, kSurface, hover);

        // ---- Google Tasks 式圆形复选框 ----
        const float boxSize = 20.0f;
        const float boxX = rx + kRowPadX;
        const float boxY = ry + (rh - boxSize) / 2.0f;
        if (r.done) {
            D2DDrawRoundRect(hdc, boxX, boxY, boxSize, boxSize, accent_, boxSize / 2.0f, 1.0f);
            BoardText::Draw(hdc, L"\u2713", boxX, boxY + 2.0f, boxSize, 12.0f,
                            kSurface, 1.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
        } else {
            D2DDrawRoundRect(hdc, boxX, boxY, boxSize, boxSize, kSurface, boxSize / 2.0f,
                             0.0f, 1.8f, kOnSurfaceVariant, 0.72f);
        }

        // ---- 文本 ----
        const float textX = boxX + boxSize + 12.0f;
        const float textW = rw - (textX - rx) - (hover ? 68.0f : 14.0f);
        const std::wstring& txt = r.text;

        const float ty = ry + (rh / 2.0f) - 18.0f;
        BoardText::Draw(hdc, txt, textX, ty, textW, (float)kFsBody,
                        r.done ? kOnSurfaceVariant : kOnSurface, r.done ? 0.75f : 1.0f,
                        r.done ? DWRITE_FONT_WEIGHT_NORMAL : DWRITE_FONT_WEIGHT_MEDIUM);

        if (r.done) {
            const float lw = (std::min)(textW, BoardText::MeasureW(txt, kFsBody));
            D2DDrawSolidRect(hdc, textX, ty + 9.0f, lw, 1.0f, kOnSurfaceVariant, 0.65f);
        }

        if (!r.sub.empty()) {
            BoardText::Draw(hdc, r.sub, textX, ty + 22.0f, textW, (float)kFsSmall, r.subColor);
        }

        // ---- 悬浮操作按钮（圆形 tonal）----
        if (hover) {
            const float dateX = rx + rw - 60.0f;
            const float btnY  = ry + (rh - 24.0f) / 2.0f;
            const COLORREF chipBg = (accent_ == kPrimary) ? kPrimaryContainer : Blend(kSurface, accent_, 0.16f);
            const COLORREF chipFg = (accent_ == kPrimary) ? kOnPrimaryContainer : AccentInk(accent_);
            D2DDrawRoundRect(hdc, dateX, btnY, 24.0f, 24.0f, chipBg, 12.0f, 1.0f);
            BoardText::Draw(hdc, L"日", dateX, btnY + 4.0f, 24.0f, 11.0f, chipFg, 1.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
            const float delX = rx + rw - 32.0f;
            D2DDrawRoundRect(hdc, delX, btnY, 24.0f, 24.0f, Blend(kSurface, kError, 0.12f), 12.0f, 1.0f);
            BoardText::Draw(hdc, L"\u2715", delX, btnY + 4.0f, 24.0f, 11.0f,
                            kError, 1.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
        }
    }

    DrawScrollBar(hdc, listX, listW, listY, listH, contentH, scroll_);
}

bool TodoListCtl::HitTestRow(float localY, int& rowIndex) const {
    rowIndex = RowAt(localY);
    return localY >= 0 && rowIndex < static_cast<int>(rows_.size());
}

void TodoListCtl::OnRowClick(int rowIndex, float localX) {
    if (rowIndex < 0 || rowIndex >= (int)rowsData_.size()) return;
    const Row r = rowsData_[rowIndex];
    if(r.header) return;
    const float rw=(float)cx-4.0f-(ContentHeight()>cy ? (float)kScrollBarW+6.0f:0.0f);
    // 命中区域与实际卡片宽度一致，包含出现滚动条时的宽度变化。
    if (localX >= 2+rw-34) {
        if (onDelete) onDelete(r.id);
    } else if(localX >= 2+rw-64) {
        if(onSchedule) onSchedule(r.id);
    } else {
        if (onToggle) onToggle(r.id);
    }
    Refresh(hWnd_);
}

void TodoListCtl::OnHoverMove(float localX, float localY) {
    (void)localX;
    int idx = -1;
    const std::wstring prev = hoverRow_;
    hoverRow_.clear();
    if (HitTestRow(localY, idx) && idx >= 0 && idx < (int)rowsData_.size())
        hoverRow_ = rowsData_[idx].id;
    if (prev != hoverRow_) Refresh(hWnd_);
}
