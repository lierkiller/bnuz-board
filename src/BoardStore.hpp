// BoardStore.hpp - 持久化层
//
// 直接复用 PoggetCore 的 VinaStorage（本体同款 .vina 读写引擎），因此白拿：
//   * 原子写入（临时文件 + ReplaceFile / 原子重命名）
//   * 自动备份 + 主文件损坏时自动回滚
//   * 进程级文件锁、并发冲突检测
// 于是我们的代码只需要关心"字段 -> 结构体"的映射。
//
// 落盘位置（跟本体同父目录，但独立子目录，绝不碰本体任何文件）：
//   %APPDATA%\Vilinko\PoggetBoard\Board.vina      设置
//   %APPDATA%\Vilinko\PoggetBoard\Data.vina       已读状态 + 待办
//   %APPDATA%\Vilinko\PoggetBoard\Data.vina.bak   自动备份
//   %APPDATA%\Vilinko\PoggetBoard\refresh.trigger 哨兵：外部程序放这个文件即可触发立即刷新
#pragma once

#include "BoardPch.hpp"
#include "BoardModel.hpp"

#include <string>
#include <vector>

class BoardStore {
public:
    BoardStore();
    ~BoardStore();

    BoardStore(const BoardStore&) = delete;
    BoardStore& operator=(const BoardStore&) = delete;

    // 数据目录（自动创建）。失败返回空串。
    const std::wstring& Dir() const { return dir_; }
    std::wstring SettingsPath() const;
    std::wstring DataPath() const;
    std::wstring TriggerPath() const;

    // 载入设置与数据。文件不存在会创建默认值。
    bool Load();

    // 保存设置 / 数据。返回是否成功。
    bool SaveSettings();
    bool SaveData();

    BoardModel::BoardSettings& Settings() { return settings_; }
    BoardModel::BoardData&     Data() { return data_; }
    const BoardModel::BoardSettings& Settings() const { return settings_; }
    const BoardModel::BoardData&     Data() const { return data_; }

    // 最近一次错误（给人看的短句）
    const std::wstring& LastError() const { return lastError_; }

    // 最近一次保存是否失败。界面靠它显示"改动存不下来"的警告 —— 不然写盘被拒
    // （权限/只读/被杀软拦）时用户完全看不出来，只会觉得"设置改了没反应"。
    bool LastSaveFailed() const { return lastSaveFailed_; }

    // ---- 业务动作 ----

    // 抓取结果合并进数据：把没见过的公告放进 unread，已见过的跳过。
    // 返回新增条数。stamp 为本次抓取成功的 Unix 秒。
    int MergeFetched(const std::vector<BoardModel::AnnounceItem>& fetched, int64_t stamp);

    // 标记某条公告已读（从 unread 移除，ID 进 seen 表）
    bool MarkRead(const std::wstring& id);

    // 全部标记已读
    int MarkAllRead();

    // 待办
    std::wstring AddTodo(const std::wstring& text);
    bool ToggleTodo(const std::wstring& id);
    bool RemoveTodo(const std::wstring& id);
    bool RenameTodo(const std::wstring& id, const std::wstring& text);
    bool SetTodoSchedule(const std::wstring& id, const std::wstring& date, int minute);
    uint64_t Revision() const { return revision_; }
    // 已完成的沉到底部，其余按创建时间倒序（新的在上）
    void SortTodos();

    // 记录一次抓取失败
    void NoteFetchFailure(const std::wstring& reason);

    // 哨兵文件是否存在（存在则消费掉并返回 true）
    bool ConsumeTrigger();

    // 把 Data.vina / Board.vina 重新写一遍（外部改过首选项时用）
    void ReloadSettingsFromDisk();

private:
    std::wstring dir_;
    std::wstring lastError_;
    bool lastSaveFailed_ = false;
    uint64_t revision_ = 0;

    BoardModel::BoardSettings settings_;
    BoardModel::BoardData     data_;

    std::vector<std::wstring> knownSeenIds_; // 加速去重

    struct Impl;
    Impl* impl_ = nullptr;
};
