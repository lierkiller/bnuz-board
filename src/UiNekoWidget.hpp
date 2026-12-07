// UiNekoWidget.hpp - 右下角悬浮异瞳猫猫挂件（5 帧内嵌 PNG + 呼吸浮动 + 点击摸头弹跳）
#pragma once

#include "BoardPch.hpp"
#include <VinaCommonCtls.hpp>
#include <memory>

class NekoWidgetCtl;

class UiNekoWidget {
public:
    UiNekoWidget();
    ~UiNekoWidget();

    void Layout(int x, int y, int size);
    void Paint(HWND hWnd, HRT rt, D2DVertexUIPanel* panel, ULONGLONG nowMs, bool anyUrgent);

    void TriggerHappy(); // 重置额度 / 完成待办
    void TriggerEat();   // 新增待办

private:
    int x_ = 0, y_ = 0, size_ = 68;
    std::shared_ptr<NekoWidgetCtl> ctl_;
};
