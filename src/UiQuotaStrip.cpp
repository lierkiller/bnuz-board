#include "BoardPch.hpp"
// UiQuotaStrip.cpp - 常驻额度倒计时横带绘制与交互
#include "UiQuotaStrip.hpp"
#include "BoardControls.hpp"
#include "BoardText.hpp"

#include <algorithm>
#include <cmath>

using namespace BoardTheme;

namespace {
    // Direct2D 旋转剩余时间圆环：底环淡色 + 弧长按 remaining/period 比例 + 整圈缓慢旋转
    void DrawRotatingArc(HRT rt, float cx, float cy, float r, float strokeW,
                         float fraction, float spinRad, COLORREF color, float alpha) {
        if (!rt || r <= 1.0f) return;
        ID2D1Factory* factory = nullptr;
        rt->GetFactory(&factory);
        if (!factory) return;

        ID2D1SolidColorBrush* bgBrush = nullptr;
        ID2D1SolidColorBrush* fgBrush = nullptr;
        rt->CreateSolidColorBrush(D2D1::ColorF(RGBToHex(color), 0.18f * alpha), &bgBrush);
        rt->CreateSolidColorBrush(D2D1::ColorF(RGBToHex(color), alpha), &fgBrush);

        if (bgBrush) {
            rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), bgBrush, strokeW);
            bgBrush->Release();
        }

        if (fgBrush) {
            // 留一点小缺口(最大 345°)，这样满血 7 天时也能看清整圈在转
            const float sweepDeg = std::clamp(fraction * 345.0f, 26.0f, 345.0f);
            constexpr float kDegToRad = 3.14159265359f / 180.0f;
            const float a0 = spinRad;
            const float a1 = spinRad + sweepDeg * kDegToRad;
            const D2D1_POINT_2F p0 = D2D1::Point2F(cx + r * std::cos(a0), cy + r * std::sin(a0));
            const D2D1_POINT_2F p1 = D2D1::Point2F(cx + r * std::cos(a1), cy + r * std::sin(a1));

            ID2D1PathGeometry* geo = nullptr;
            if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(geo->Open(&sink)) && sink) {
                    sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddArc(D2D1::ArcSegment(
                        p1, D2D1::SizeF(r, r), 0.0f,
                        D2D1_SWEEP_DIRECTION_CLOCKWISE,
                        sweepDeg >= 180.0f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    sink->Release();
                }

                ID2D1StrokeStyle* style = nullptr;
                D2D1_STROKE_STYLE_PROPERTIES props = D2D1::StrokeStyleProperties(
                    D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND);
                factory->CreateStrokeStyle(props, nullptr, 0, &style);

                rt->DrawGeometry(geo, fgBrush, strokeW, style);
                if (style) style->Release();
                geo->Release();
            }
            fgBrush->Release();
        }
        factory->Release();
    }
} // namespace

class QuotaStripCtl : public VertexUIControl {
public:
    struct CardLayout {
        int origIndex = -1;
        float x = 0, y = 0, w = 0, h = 0;
        float resetX = 0, resetY = 0, resetSz = 20.0f;
    };

    void Update(int ax, int ay, int aw, int ah,
                const std::vector<BoardQuota::Timer>& items,
                const BoardQuota::Palette& palette,
                int64_t now, float pulse, float spinRad) {
        x = ax; y = ay; cx = aw; cy = ah;
        items_ = items;
        palette_ = palette;
        now_ = now;
        pulse_ = pulse;
        spinRad_ = spinRad;
        ComputeLayout();
    }

    bool Wheel(int px, int py, int notches) {
        if (px < x || px >= x + cx || py < y || py >= y + cy) return false;
        if (maxScroll_ <= 0.5f) return false;
        scrollX_ = std::clamp(scrollX_ - notches * 48.0f, 0.0f, maxScroll_);
        ComputeLayout();
        return true;
    }

    std::function<void(int)> onEdit;
    std::function<void(int)> onReset;

    virtual VertexUIPos GetCurrentRect() { return { x, y, cx, cy }; }

    virtual void CreateInheritedCtl(HWND hWnd, HRT rt, std::shared_ptr<QuotaStripCtl>) {
        hWnd_ = hWnd;
        Paint(rt);
    }

    virtual int AddEvent(const vinaPoint& pt, vinaEvent ev) {
        const float px = (float)pt.x;
        const float py = (float)pt.y;
        const bool inside = (px >= x && px < x + cx && py >= y && py < y + cy);

        if (ev == vinaEvent::mouseUnfocus) {
            IsHoverd = false;
            pressed_ = false;
            hoverCard_ = -1; hoverReset_ = false; hoverAdd_ = false;
            return 0;
        }
        if (ev == vinaEvent::mouseOver) {
            IsHoverd = inside;
            int nhCard = -1; bool nhReset = false, nhAdd = false;
            if (inside) HitTest(px, py, nhCard, nhReset, nhAdd);
            if (nhCard != hoverCard_ || nhReset != hoverReset_ || nhAdd != hoverAdd_) {
                hoverCard_ = nhCard; hoverReset_ = nhReset; hoverAdd_ = nhAdd;
                if (hWnd_) Refresh(hWnd_);
            }
            return 0;
        }
        if (ev == vinaEvent::mouseDown) {
            pressed_ = inside;
            return 0;
        }
        if (ev == vinaEvent::mouseUp) {
            const bool fire = pressed_ && inside;
            pressed_ = false;
            if (!fire) return 0;
            int card = -1; bool reset = false, add = false;
            HitTest(px, py, card, reset, add);
            if (add) {
                if (onEdit) onEdit(-1);
            } else if (card >= 0) {
                if (reset) { if (onReset) onReset(card); }
                else       { if (onEdit)  onEdit(card);  }
            }
            if (hWnd_) Refresh(hWnd_);
        }
        return 0;
    }

private:
    static constexpr float kPadX = 16.0f;
    static constexpr float kGap  = 8.0f;
    static constexpr float kAddSz = 28.0f;

    void ComputeLayout() {
        cards_.clear();
        std::vector<int> enabledIdx;
        for (int i = 0; i < (int)items_.size(); ++i) {
            if (items_[i].enabled) enabledIdx.push_back(i);
        }
        addX_ = (float)x + cx - kPadX - kAddSz;
        addY_ = (float)y + (cy - kAddSz) / 2.0f;
        vpX_  = (float)x + kPadX;
        vpW_  = (std::max)(60.0f, (float)cx - kPadX * 2.0f - kAddSz - kGap);

        if (enabledIdx.empty()) {
            maxScroll_ = 0.0f;
            scrollX_ = 0.0f;
            return;
        }

        const int n = (int)enabledIdx.size();
        const float evenW = (vpW_ - kGap * (n - 1)) / (float)n;
        const float cardW = (n <= 3) ? evenW : (std::max)(120.0f, evenW);
        const float totalW = n * cardW + (n - 1) * kGap;
        maxScroll_ = (n <= 3) ? 0.0f : (std::max)(0.0f, totalW - vpW_);
        scrollX_ = std::clamp(scrollX_, 0.0f, maxScroll_);

        const float cardY = (float)y + 3.0f;
        const float cardH = (float)cy - 6.0f;
        for (int k = 0; k < n; ++k) {
            CardLayout c;
            c.origIndex = enabledIdx[k];
            c.x = vpX_ - scrollX_ + k * (cardW + kGap);
            c.y = cardY;
            c.w = cardW;
            c.h = cardH;
            c.resetSz = 20.0f;
            c.resetX = c.x + c.w - 24.0f;
            c.resetY = c.y + c.h - 22.0f;
            cards_.push_back(c);
        }
    }

    void HitTest(float px, float py, int& cardOrigIdx, bool& onResetBtn, bool& onAddBtn) const {
        cardOrigIdx = -1; onResetBtn = false; onAddBtn = false;
        if (cards_.empty()) {
            if (px >= x + kPadX && px < x + cx - kPadX && py >= y + 10 && py < y + cy - 10)
                onAddBtn = true;
            return;
        }
        if (px >= addX_ - 2 && px < addX_ + kAddSz + 2 && py >= addY_ - 2 && py < addY_ + kAddSz + 2) {
            onAddBtn = true;
            return;
        }
        if (px < vpX_ || px >= vpX_ + vpW_) return;
        for (const auto& c : cards_) {
            if (px >= c.x && px < c.x + c.w && py >= c.y && py < c.y + c.h) {
                cardOrigIdx = c.origIndex;
                if (px >= c.resetX - 2 && px < c.resetX + c.resetSz + 2 &&
                    py >= c.resetY - 2 && py < c.resetY + c.resetSz + 2) {
                    onResetBtn = true;
                }
                return;
            }
        }
    }

    void Paint(HRT rt) {
        if (!rt) return;
        if (cards_.empty()) {
            const float bx = (float)x + kPadX;
            const float by = (float)y + 12.0f;
            const float bw = (float)cx - kPadX * 2.0f;
            const float bh = 40.0f;
            const COLORREF bg = (IsHoverd && hoverAdd_) ? Blend(kSurfaceContainerHigh, kOnSurface, kStateHover) : kSurfaceContainerHigh;
            D2DDrawRoundRect(rt, bx, by, bw, bh, bg, bh / 2.0f, 1.0f);
            BoardText::Draw(rt, L"\uFF0B 添加额度提醒", bx + 8.0f, by + 11.0f, bw - 16.0f,
                            13.0f, kOnSurfaceVariant, 1.0f, DWRITE_FONT_WEIGHT_MEDIUM, true);
            return;
        }

        // 卡片视口（超宽时横向裁剪）
        {
            ListClip clip(rt, vpX_, (float)y, vpW_, (float)cy);
            for (const auto& c : cards_) {
                if (c.x + c.w < vpX_ || c.x > vpX_ + vpW_) continue;
                const auto& q = items_[c.origIndex];
                const int64_t rem   = BoardQuota::Remaining(q, now_);
                const int64_t nextR = BoardQuota::NextReset(q, now_);
                const COLORREF col  = BoardQuota::ColorFor(rem, palette_);
                const bool urgent   = BoardQuota::IsUrgent(rem);
                const float alpha   = urgent ? (0.55f + 0.45f * pulse_) : 1.0f;

                const bool hovered = IsHoverd && (hoverCard_ == c.origIndex);
                COLORREF cardBg = Blend(kSurface, col, 0.12f);
                if (hovered) cardBg = Blend(cardBg, kOnSurface, 0.05f);
                D2DDrawRoundRect(rt, c.x, c.y, c.w, c.h, cardBg, (float)kCardRad, alpha);

                // 左侧旋转剩余时间圆环（3 张窄卡自动紧凑为 24px 环，2 张宽卡用 34px 环）
                const bool compact = (c.w < 148.0f);
                const float ringR = compact ? 11.0f : 15.0f;
                const float ringCX = c.x + (compact ? 18.0f : 24.0f);
                const float ringCY = c.y + c.h / 2.0f;
                const float frac = (float)((double)rem / (double)BoardQuota::PeriodSec(q));
                DrawRotatingArc(rt, ringCX, ringCY, ringR, compact ? 2.6f : 3.2f, frac, spinRad_, col, alpha);

                const float textX = c.x + (compact ? 35.0f : 47.0f);
                const float textW = (std::max)(24.0f, c.w - (textX - c.x) - 8.0f);

                // 名称
                BoardText::Draw(rt, q.name, textX, c.y + 5.0f, textW,
                                11.5f, kOnSurface, alpha, DWRITE_FONT_WEIGHT_MEDIUM);

                // 大号剩余时间（Segoe UI Variable）
                const COLORREF numClr = Blend(col, kOnSurface, 0.15f);
                BoardText::Draw(rt, BoardQuota::FormatRemaining(rem),
                                textX, c.y + 19.0f, textW,
                                compact ? 15.0f : 17.0f, numClr, alpha, DWRITE_FONT_WEIGHT_SEMI_BOLD, false, false, true);

                // 底行：下次重置时间 + ↻ 按钮
                BoardText::Draw(rt, BoardQuota::FormatResetAt(nextR, now_),
                                textX, c.y + 41.0f, (std::max)(16.0f, textW - 22.0f),
                                10.5f, kOnSurfaceVariant, alpha);

                if (hovered && hoverReset_) {
                    D2DDrawRoundRect(rt, c.resetX, c.resetY, c.resetSz, c.resetSz,
                                     kOnSurface, c.resetSz / 2.0f, 0.10f);
                }
                BoardText::Draw(rt, L"\u21BB", c.resetX, c.resetY + 2.0f, c.resetSz,
                                12.0f, kOnSurfaceVariant, alpha, DWRITE_FONT_WEIGHT_NORMAL, true);
            }
        }

        // 右侧圆形「+」按钮
        const COLORREF addBg = (IsHoverd && hoverAdd_) ? Blend(kSurfaceContainerHigh, kOnSurface, kStateHover) : kSurfaceContainerHigh;
        D2DDrawRoundRect(rt, addX_, addY_, kAddSz, kAddSz, addBg, kAddSz / 2.0f, 1.0f);
        BoardText::Draw(rt, L"+", addX_, addY_ + 4.0f, kAddSz, 16.0f,
                        kOnSurfaceVariant, 1.0f, DWRITE_FONT_WEIGHT_NORMAL, true);
    }

    HWND hWnd_ = nullptr;
    std::vector<BoardQuota::Timer> items_;
    BoardQuota::Palette palette_{};
    int64_t now_ = 0;
    float pulse_ = 1.0f;
    float spinRad_ = 0.0f;
    float vpX_ = 0, vpW_ = 0, addX_ = 0, addY_ = 0;
    float scrollX_ = 0, maxScroll_ = 0;
    std::vector<CardLayout> cards_;
    int  hoverCard_ = -1;
    bool hoverReset_ = false;
    bool hoverAdd_ = false;
    bool pressed_ = false;
};

UiQuotaStrip::UiQuotaStrip() : ctl_(std::make_shared<QuotaStripCtl>()) {}
UiQuotaStrip::~UiQuotaStrip() = default;

void UiQuotaStrip::Layout(int x, int y, int w) { x_ = x; y_ = y; w_ = w; }

void UiQuotaStrip::Paint(HWND hWnd, HRT rt, D2DVertexUIPanel* panel,
                         const std::vector<BoardQuota::Timer>& items,
                         const BoardQuota::Palette& palette,
                         int64_t now, float pulse, float spinRad) {
    (void)hWnd; (void)rt;
    ctl_->Update(x_, y_, w_, Height(), items, palette, now, pulse, spinRad);
    ctl_->onEdit  = onEdit;
    ctl_->onReset = onReset;
    panel->Add(ctl_);
}

bool UiQuotaStrip::Wheel(int px, int py, int notches) {
    return ctl_ && ctl_->Wheel(px, py, notches);
}
