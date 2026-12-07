// BoardControls.hpp - 自绘列表控件
//
// 为什么自己画而不用现成控件：本体收纳盒的列表本来就是直接 D2D 画出来的
// （见源码符号 PoggetDesktopContainer / VinaIconManager 那一套），
// 现成控件里没有"可滚动列表 + 行内按钮"这种组合。
//
// 坐标约定（吃了 VinaUI 的坑，先记下来）：
//   * Set 收到的 x/y/cx/cy 是"逻辑像素"，也就是已经乘过 gScale 的值。
//   * 父面板做命中测试时会把鼠标坐标乘 gScale，所以两边是自洽的。
//   * D2D 渲染目标使用 DIP，所以直接按 Set 的数值画即可。
//   * 父面板的 Set() 每帧会清空控件表，所以每个控件每帧都必须重新 Add。
#pragma once

#include "BoardPch.hpp"

#include <VinaCommonCtls.hpp>
#include "Theme.hpp"

#include <functional>
#include <string>
#include <vector>

// 复用按钮事件，使用与看板卡片一致的浅色绘制。
class BoardButton : public VinaButton {
public:
    void CreateCtl(HWND h, HRT rt) override;
};

// M3 胶囊输入框：无静息描边，聚焦时画 2px 强调色胶囊描边。
class BoardEdit : public VinaEdit {
public:
    void SetM3(int ax, int ay, int aw, int ah, unsigned long bg, unsigned long fg,
               unsigned long focusAccent, const std::wstring& ph, float fs) {
        bx_ = ax; by_ = ay; bw_ = aw; bh_ = ah;
        bg_ = bg; fg_ = fg; focusAccent_ = focusAccent; placeholder_ = ph; fs_ = fs;
    }
    void CreateCtl(HWND h, HRT rt) override;
private:
    int bx_ = 0, by_ = 0, bw_ = 0, bh_ = 0;
    unsigned long bg_ = BoardTheme::kSurfaceContainerHigh;
    unsigned long fg_ = BoardTheme::kOnSurface;
    unsigned long focusAccent_ = BoardTheme::kPrimary;
    std::wstring placeholder_;
    float fs_ = (float)BoardTheme::kFsBody;
};

// ---------------------------------------------------------------- 基类

// 一格滚轮滚多少像素。行高 72，一格 2/3 行、三格一行，跟本体列表的手感接近。
static constexpr float kNotchStep = 48.0f;

// 把绘制裁剪到列表矩形内（RAII，保证 Pop 一定配对）。
//
// 【为什么必须裁剪】滚动之后，最上面那一行只露出一半 —— 不裁剪的话它的卡片背景和
// 文字会**画到列表矩形外面**，压住页签栏、状态行和底部按钮条。因为 GDI/D2D 的
// 绘制本身没有边界概念，`if (ry > listY + listH) break;` 只能拦住"整行都在下面"的行，
// 拦不住"上半截跑到列表上面"的行。这个现象就是用户报的"卡片盖住页签栏"。
struct ListClip {
    HRT  rt     = nullptr;
    bool active = false;

    ListClip(HRT r, float x, float y, float w, float h) : rt(r) {
        if (!rt) return;
        rt->PushAxisAlignedClip(D2D1::RectF(x, y, x + w, y + h),
                                D2D1_ANTIALIAS_MODE_ALIASED);
        active = true;
    }
    ~ListClip() { if (active) rt->PopAxisAlignedClip(); }

    ListClip(const ListClip&)            = delete;
    ListClip& operator=(const ListClip&) = delete;
};

class BoardListCtl : public VertexUIControl {
public:
    // 列表区域（逻辑像素）
    void Set(int x, int y, int cx, int cy) {
        this->x = x; this->y = y; this->cx = cx; this->cy = cy;
        RecalcMax();
    }

    // 每帧由 tabs 调用：把行高数组交进来，控件负责滚动与绘制
    void SetRows(std::vector<int> heights, float contentTop) {
        rows_ = std::move(heights);
        contentTop_ = contentTop;
        rowEnds_.clear();
        rowEnds_.reserve(rows_.size());
        int total = 0;
        for (int height : rows_) rowEnds_.push_back(total += height);
        RecalcMax();
    }

    void SetAccent(unsigned long c) { accent_ = c; }
    void SetEmptyHint(const std::wstring& h) { emptyHint_ = h; }
    void SetEnabledRows(bool en) { enabled_ = en; }

    // 滚到底部（新增待办后自动跳过去看）
    void ScrollToBottom() { scroll_ = maxScroll_; }
    void ScrollToTop() { scroll_ = 0; }

    // 滚轮。pt 是**逻辑像素**（已乘过 gScale，跟 AddEvent 收到的坐标同一套）。
    //   notches > 0 = 滚轮向上 = 内容往上走 = scroll_ 变小
    // 返回 true 表示这一下归本列表管（光标在列表范围内），调用方就别再转给别人了。
    bool Wheel(int px, int py, int notches) {
        if (px < x || px >= x + cx || py < y || py >= y + cy) return false;
        if (notches != 0) {
            scroll_ -= (float)notches * kNotchStep;
            ClampScroll();
        }
        return true;
    }

    // 第 i 行的顶部 Y，**相对于本控件左上角**。
    //
    // 注意这里不能加控件自身的 y：绘制时代码会写 listY + RowTop(i)。
    // 之前这里返回的是"窗口绝对坐标"（contentTop_ - scroll_ + Σh），绘制却又
    // 当成本地坐标直接用，于是整个列表被画到控件上方 86px 处、压住了页签栏 ——
    // 就是"待办卡片盖住页签、文字被切一半"那个 bug。
    float RowTop(int i) const {
        return contentTop_ - scroll_ + (i > 0 ? rowEnds_[i-1] : 0);
    }

    virtual void Paint(HRT hdc) = 0;
    virtual bool HitTestRow(float localY, int& rowIndex) const = 0;
    virtual void OnRowClick(int rowIndex, float localX) {}

    // 行内按钮热点：返回按钮矩形（局部坐标，相对列表左上角）
    struct Hotspot { float x, y, w, h; };

    virtual void OnHoverMove(float localX, float localY) { (void)localX; (void)localY; }

    float Scroll() const { return scroll_; }

    // ---------------- VertexUIControl 接口 ----------------
    // 注意：这里不能写 override。VinaUI 基类里声明的是
    //    virtual void CreateCtl(const wchar_t*, HWND, HDC, int,int,int,int, ...)
    //    virtual VertexUIPos GetCurrentRect()
    // 跟我们要重写的版本签名不一致，属于"平行"的多态接口：
    // 父面板最终会调到这里，但编译器不认为它在重写基类方法。

    virtual void CreateCtl(HWND hWnd, HRT hdc) {
        this->hWnd_ = hWnd;
        // 滚轮**不在这里**处理：panel 的 instScrollDepth 是"谁先读谁消费"的共享变量，
        // 而且 VinaWindow 塞进去的是 -(HIWORD * 0.15) 这种带方向的半成品，
        // 早先照抄成 scroll_ -= delta 方向正好反了、往下滚滚不动（见 Wheel）。
        // 现在统一由 BoardWindow 在 WM_MOUSEWHEEL 里按光标位置派发到这里。
        Paint(hdc);
    }

virtual VertexUIPos GetCurrentRect() {
        VertexUIPos p{ x, y, cx, cy };
        return p;
    }

    // VinaUI 的父面板通过这个入口把控件挂上去（模板 Add<T> 会调它）。
    // VinaUI 里每个控件都提供这个重载，签名必须完全一致，否则 Add 找不到匹配。
    virtual void CreateInheritedCtl(HWND hWnd, HRT hdc, std::shared_ptr<BoardListCtl> vuic) {
        this->hWnd_ = hWnd;
        CreateCtl(hWnd, hdc);
    }

    virtual int AddEvent(const vinaPoint& pt, vinaEvent ev) {
        // pt 是逻辑像素（父面板已乘过 gScale）
        const float lx = (float)pt.x - (float)x;
        const float ly = (float)pt.y - (float)y;
        const bool inside = (lx >= 0 && lx < cx && ly >= 0 && ly < cy);

        if (ev == vinaEvent::mouseOver) {
            IsHoverd = inside;
            // 悬浮高亮和绘制必须用同一套 Y 原点，否则会高亮到上一行（见 RowAreaY）
            if (inside) OnHoverMove(lx, RowAreaY(ly));
            return 0;
        }

        if (!enabled_) return 0;

        if (ev == vinaEvent::mouseDown) {
            IsPushed = inside;
            pressed_ = inside;   // 自己记按下状态，不能依赖基类的 IsPushed（见成员声明处）
            if (inside) Refresh(hWnd_);
            return 0;
        }

        if (ev == vinaEvent::mouseUp) {
            const bool pressed = pressed_;
            pressed_ = false;
            IsPushed = false;
            if (pressed && inside) {
                int row = -1;
                if (HitTestRow(RowAreaY(ly), row)) OnRowClick(row, lx);
            }
            Refresh(hWnd_);
            return 0;
        }
        return 0;
    }

protected:
    // 把"列表局部 Y"换算成"行区 Y"。
    // 行是从 contentTop_ - scroll_ 开始画的（见 RowTop），所以命中测试必须减掉
    // contentTop_ 再加上 scroll_；直接拿列表局部 Y 去比对行累计高度，列表一滚动
    // 就会整体错开一整行 —— 表现就是"点第二条、命中的却是第一条"。
    float RowAreaY(float listLocalY) const { return listLocalY - contentTop_ + scroll_; }

    float ContentHeight() const { return rowEnds_.empty() ? 0.0f : static_cast<float>(rowEnds_.back()); }
    int RowAt(float y) const {
        return static_cast<int>(std::upper_bound(rowEnds_.begin(), rowEnds_.end(), y) - rowEnds_.begin());
    }
    std::vector<int> rowEnds_;
    void RecalcMax() {
        const float total = ContentHeight();
        maxScroll_ = (std::max)(0.0f, total - (float)cy + 4.0f);
        ClampScroll();
    }

    void ClampScroll() {
        if (scroll_ < 0) scroll_ = 0;
        if (scroll_ > maxScroll_) scroll_ = maxScroll_;
    }

    HWND hWnd_ = nullptr;
    std::vector<int> rows_;
    // 为什么不用基类的 IsPushed 判断"这是一次点击"：
    // VinaUI 的 D2DVertexUIPanel::AddEvent 在派发 mouseUp 之前，会先对控件表里
    // 每个控件调 ResetClickFlag()，把 IsPushed 清成 false（VertexUI.Control.hpp
    // 的 mouseUp/mouseUnfocus 预循环）。所以这里必须自己留一份按下状态。
    bool pressed_ = false;
    float contentTop_ = 0;
    float scroll_ = 0;
    float maxScroll_ = 0;
    unsigned long accent_ = BoardTheme::kAccent;
    std::wstring emptyHint_;
    bool enabled_ = true;
};

// ---------------------------------------------------------------- 公告列表

class AnnounceListCtl : public BoardListCtl {
public:
    struct Row {
        std::wstring id;
        std::wstring category;
        std::wstring title;
        std::wstring metadata;
        bool twoLines = false;
        bool         isNew = false;   // 本次启动后新抓到的，加个小圆点
        int          height = 46;     // 有分类的行更高
    };

    void SetRows2(std::vector<Row> rows) {
        rowsData_ = std::move(rows);
        std::vector<int> hs;
        hs.reserve(rowsData_.size());
        for (const auto& r : rowsData_) hs.push_back(r.height);
        SetRows(std::move(hs), 8.0f);
    }

    std::function<void(const std::wstring& id)> onOpen;

    virtual void Paint(HRT hdc);
    virtual bool HitTestRow(float localY, int& rowIndex) const;
    virtual void OnRowClick(int rowIndex, float localX);
    virtual void OnHoverMove(float localX, float localY);

private:
    std::vector<Row> rowsData_;
    int hoverIndex_ = -1;
};

// ---------------------------------------------------------------- 待办列表

class TodoListCtl : public BoardListCtl {
public:
    struct Row {
        std::wstring id;
        std::wstring text;
        std::wstring sub;     // "3 天前创建" / "已完成"
        bool         done = false;
        bool         header = false;
        int          height = 60;
        unsigned long subColor = BoardTheme::kTextMuted;
    };

    void SetRows2(std::vector<Row> rows, int rowH = 60) {
        rowsData_ = std::move(rows);
        std::vector<int> hs;
        for(const auto& r:rowsData_) hs.push_back(r.height);
        SetRows(std::move(hs), 8.0f);
    }

    std::function<void(const std::wstring& id)> onToggle;
    std::function<void(const std::wstring& id)> onDelete;
    std::function<void(const std::wstring& id)> onSchedule;

    virtual void Paint(HRT hdc);
    virtual bool HitTestRow(float localY, int& rowIndex) const;
    virtual void OnRowClick(int rowIndex, float localX);
    virtual void OnHoverMove(float localX, float localY);

private:
    std::vector<Row> rowsData_;
    std::wstring hoverRow_;
    int rowH_ = 44;
};
