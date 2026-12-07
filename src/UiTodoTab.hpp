// UiTodoTab.hpp - 待办页
#pragma once

#include "BoardPch.hpp"
#include "BoardStore.hpp"
#include "BoardControls.hpp"
#include "BoardSurface.hpp"
#include "BoardSchedule.hpp"

#include <memory>
#include <string>

class TodoListCtl;

class UiTodoTab {
public:
    void Layout(int x, int y, int cx, int cy);
    void Paint(HWND hWnd, HRT hdc, D2DVertexUIPanel* panel);

    void SetStore(BoardStore* store) { store_ = store; }
    void SetAccent(unsigned long c) { accent_ = c; }

    // 供外部（比如快捷键）把焦点丢进输入框
    void FocusInput() { wantFocus_ = true; }

    // ---- 给窗口过程用的接口 ----
    //
    // 为什么需要这些：**桌面层窗口不是前台窗口，Windows 就不会把键盘消息发给它**，
    // 所以 VinaEdit 那套"点一下拿到 IsFocused、然后靠 WM_CHAR 收字"在桌面层下走不通。
    // 窗口过程拿到按键后直接调下面的接口写进输入框（同时也会尝试正常激活窗口）。
    struct InputBox { int x = 0, y = 0, w = 0, h = 0; };
    InputBox InputRect() const { return inputRect_; }
    bool InputHit(int x, int y) const {
        return x >= inputRect_.x && x < inputRect_.x + inputRect_.w
            && y >= inputRect_.y && y < inputRect_.y + inputRect_.h;
    }
    // 让输入框进入可输入状态（画出光标）
    void BeginTyping();
    // 虚拟键（VK_BACK / VK_RETURN / VK_ESCAPE …）。返回 true 表示已消费。
    bool HandleKey(unsigned long vk);
    // 字符输入（WM_CHAR 的 wParam）。返回 true 表示已消费。
    bool HandleChar(wchar_t ch);
    // 正在输入中（输入框有焦点）
    bool IsTyping() const;
    bool IsModal() const { return modal_; }
    void OpenPendingSchedule();

    // 滚轮：x/y 是客户区坐标，notches > 0 = 向上滚。
    bool Wheel(int x, int y, int notches);

private:
    void RebuildRows();
    void CommitInput();
    void ClearFinished();
    void DrawHeader(HRT rt);
    void HeaderClick(int x,int y);
    void SetQuickDate(int daysAhead);
    void PickSchedule(const std::wstring& id);
    void Dirty() { cachedRevision_ = UINT64_MAX; }

    BoardStore* store_ = nullptr;

    std::shared_ptr<TodoListCtl>  list_    = std::make_shared<TodoListCtl>();
    std::shared_ptr<BoardEdit>    input_   = std::make_shared<BoardEdit>();
    std::shared_ptr<VinaButton>   btnAdd_  = std::make_shared<BoardButton>();
    std::shared_ptr<VinaButton>   btnClear_= std::make_shared<BoardButton>();
    std::shared_ptr<VinaButton>   btnDate_ = std::make_shared<BoardButton>();
    std::shared_ptr<BoardSurface> header_ = std::make_shared<BoardSurface>();

    unsigned long accent_ = BoardTheme::kAccent;
    int x_ = 0, y_ = 0, cx_ = 0, cy_ = 0;
    bool wantFocus_ = false;
    bool inputInit_ = false;
    InputBox inputRect_{};
    HWND hWnd_ = nullptr;      // 记下来，打字后需要 InvalidateRect 触发重绘

    std::shared_ptr<VinaButton> btnToday_ = std::make_shared<BoardButton>();
    std::shared_ptr<VinaButton> btnTomorrow_ = std::make_shared<BoardButton>();
    std::wstring cachedMonth_;
    int doneCount_ = 0;
    int pendingCount_ = 0, selectedCount_ = 0;
    uint64_t cachedRevision_ = UINT64_MAX;
    int cachedMinute_ = -1, cachedView_ = -1;
    bool cachedDone_ = false, modal_ = false;
    std::wstring cachedDay_, selectedDate_, month_, draftDate_;
    int draftMinute_ = -1;
    std::array<std::wstring,42> cells_{};
    std::map<std::wstring,int> dayCounts_;
    int headerHeight_ = 44;
    std::optional<std::wstring> pendingSchedule_;
};
inline constexpr UINT kMsgPickSchedule=WM_APP+20;
