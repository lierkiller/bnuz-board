// UiQuotaStrip.hpp - 页签上方的常驻 AI 额度重置倒计时横带
#pragma once

#include "BoardPch.hpp"
#include "BoardQuota.hpp"
#include "Theme.hpp"

#include <VinaCommonCtls.hpp>
#include <functional>
#include <memory>
#include <vector>

class QuotaStripCtl;

class UiQuotaStrip {
public:
    UiQuotaStrip();
    ~UiQuotaStrip();

    int  Height() const { return BoardTheme::kQuotaStripH; }
    void Layout(int x, int y, int w);
    void Paint(HWND hWnd, HRT rt, D2DVertexUIPanel* panel,
               const std::vector<BoardQuota::Timer>& items,
               const BoardQuota::Palette& palette,
               int64_t now, float pulse, float spinRad);
    bool Wheel(int px, int py, int notches);

    std::function<void(int index)> onEdit;   // -1 = 新增
    std::function<void(int index)> onReset;  // 原始下标

private:
    int x_ = 0, y_ = 0, w_ = 0;
    std::shared_ptr<QuotaStripCtl> ctl_;
};
