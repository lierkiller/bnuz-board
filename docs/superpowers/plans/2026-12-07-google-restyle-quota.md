# Google 风改版 + AI 额度倒计时 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把 BNUZ公告待办换成 Material 3 浅色外观，并在页签上方加一条可编辑、按剩余时间变色的 AI 额度重置倒计时。

**Architecture:** 纯逻辑（周期推算、颜色插值、文案）放进不依赖 VinaUI 的 `BoardQuota.hpp`，由 `ScheduleTests` 覆盖；持久化走现有 `BoardStore` 的 `Board.vina`；绘制在现有 D2D `PaintMain` 流程里新增 `UiQuotaStrip`；编辑弹窗仿 `BoardDatePicker` 用原生 Win32。所有碰 VinaUI 的 `.cpp` 仍只经 `BoardUi.cpp` 引入。

**Tech Stack:** C++20 / Direct2D + DirectWrite / VinaUI / PoggetCore VinaStorage / Win32 Common Controls v6 / MSBuild v145

**Spec:** `docs/superpowers/specs/2026-12-07-google-restyle-quota-design.md`

## Global Constraints
- 不新增运行时依赖；不改 Pogget 本体与 `..\VinaUI`、`..\PoggetCore` 下任何文件。
- 碰 VinaUI 的实现只能 `#include` 进 `src/BoardUi.cpp`；`BoardQuota.hpp` 不得包含 VinaUI。
- 配色：surface `#FFFFFF`、surfaceContainer `#F0F4F9`、surfaceContainerHigh `#E9EEF6`、primary `#0B57D0`、primaryContainer `#D3E3FD`、onSurface `#1F1F1F`、onSurfaceVariant `#444746`、outlineVariant `#C4C7C5`、error `#B3261E`。
- 额度色默认：green `#1E8E3E`、amber `#F9AB00`、red `#D93025`；节点 7 天 / 1 天 / 1 小时，按剩余秒数的对数插值。
- 圆角：窗口 16、卡片 12、页签/按钮/输入框/chip 为胶囊、复选框圆形；卡片无描边无阴影。
- 字体：中文 `Microsoft YaHei UI`，倒计时数字 `Segoe UI Variable`（缺失时回落 `Segoe UI`）。
- 额度条高 64（逻辑像素）；默认窗口高 620。
- 构建：`build.cmd Release`；产物 `x64\Release\BNUZ公告待办.exe`，构建后 `icacls ... /setintegritylevel Medium`（build.cmd 里的文件名还是旧的 `PoggetBoard.exe`，Task 1 顺手修正）。
- 回归一律用 `POGGET_BOARD_DATA_DIR` 指向 `tests\` 下隔离目录，绝不碰真实 `%APPDATA%\Vilinko\PoggetBoard`。
- 本目录不是 git 仓库：每个 Task 结束用「备份快照」代替 commit（见 Task 0）。

## Review Focus
1. 系统时间被往回调 / anchor 在未来：下次重置仍须是「第一个 > now 的 anchor + k·period」（k 可为负），剩余时间不得为负或超过一个周期 → Task 1 测试 `future anchor`。
2. 改周期天数后：用编辑框里的「下次重置时刻」反推 anchor，不得跳到错误日期 → Task 1 测试 `anchor from next reset`。
3. 旧版 `Board.vina`（无额度字段、粉色 accent、windowH=560）首次加载：生成 GPT/Gemini 两条、accent 迁移为 `#0B57D0`、高度补到 620，且只迁移一次 → Task 2 测试 `legacy migration once`。
4. 窗口隐藏 / 贴边收起 / 全屏避让 / 系统关闭动画时，呼吸定时器必须停止，不能空转耗电 → Task 7 手测清单 + 代码审查点。
5. 额度条目为 0 条或超过 3 条：0 条显示「添加额度提醒」入口；>3 条卡片最小宽 120，超出可滚轮横向滚动 → Task 6 截图验证。

---

### Task 0: 备份

- [ ] **Step 1:** 复制整个 `board\` 到 `F:\MyWorld\BAK\_项目\PoggetBoard\Google改版前-<yyyyMMdd-HHmmss>\`（排除 `x64\*\obj`、`tests\obj`）。
- [ ] **Step 2:** 确认备份内存在 `src\BoardWindow.cpp` 与 `x64\Release\BNUZ公告待办.exe`。

之后每个 Task 完成后，把改动过的 `src\` 和 `tests\*.cpp` 复制到 `F:\MyWorld\BAK\_项目\PoggetBoard\Google改版-T<N>\`。

---

### Task 1: 额度纯逻辑 `BoardQuota.hpp`

**Files:**
- Create: `src/BoardQuota.hpp`
- Modify: `tests/ScheduleTests.cpp`（在 `wmain` 末尾汇总前追加检查）
- Modify: `build.cmd`（成功提示与 icacls 目标改为 `BNUZ公告待办.exe`）

**Interfaces:**
- Produces（`namespace BoardQuota`，全部 `inline`，只依赖 `<Windows.h>` 的 `COLORREF/RGB` 与 `<cmath>`、`<string>`）：
  - `struct Timer { std::wstring id, name; int64_t anchor = 0; int periodDays = 7; bool enabled = true; };`
  - `struct Palette { COLORREF green = RGB(0x1E,0x8E,0x3E), amber = RGB(0xF9,0xAB,0x00), red = RGB(0xD9,0x30,0x25); };`
  - `int64_t PeriodSec(const Timer&)` — `clamp(periodDays,1,60) * 86400`
  - `int64_t NextReset(const Timer&, int64_t now)` — 第一个严格大于 now 的 `anchor + k·period`（k ∈ ℤ，用向下取整除法）
  - `int64_t Remaining(const Timer&, int64_t now)` — `NextReset - now`，范围 (0, period]
  - `int64_t AnchorFromNextReset(int64_t nextReset, int periodDays)` — 直接返回 `nextReset - PeriodSec`
  - `COLORREF ColorFor(int64_t remainingSec, const Palette&)` — r≥604800 → green；86400≤r<604800 → green→amber，t = ln(604800/r)/ln(7)；3600≤r<86400 → amber→red，t = ln(86400/r)/ln(24)；r<3600 → red
  - `bool IsUrgent(int64_t remainingSec)` — `< 3600`
  - `bool IsUnderDay(int64_t remainingSec)` — `< 86400`
  - `std::wstring FormatRemaining(int64_t sec)` — ≥86400：`L"3天 14小时"`；<86400：`L"05:42:17"`（两位补零）
  - `std::wstring FormatResetAt(int64_t resetUnix, int64_t now)` — 同一天 `L"今天 23:00"`，次日 `L"明天 08:00"`，7 天内 `L"周一 08:00"`，否则 `L"12-14 08:00"`（本地时区）

- [ ] **Step 1: 写失败测试**（追加到 `ScheduleTests.cpp`，`#include "../src/BoardQuota.hpp"`）

```cpp
using namespace BoardQuota;
Timer q; q.anchor = 1'000'000; q.periodDays = 7;
check(NextReset(q, 1'000'000) == 1'000'000 + 604800, "reset exactly at anchor rolls forward");
check(NextReset(q, 1'000'000 + 604800*3 + 5) == 1'000'000 + 604800*4, "multi period roll");
check(NextReset(q, 1'000'000 - 10) == 1'000'000, "future anchor");
check(Remaining(q, 1'000'000 - 604800*2 - 1) > 0 && Remaining(q, 1'000'000 - 604800*2 - 1) <= 604800, "remaining within one period");
check(AnchorFromNextReset(2'000'000, 7) == 2'000'000 - 604800, "anchor from next reset");
q.periodDays = 0; check(PeriodSec(q) == 86400, "period clamp low");
q.periodDays = 999; check(PeriodSec(q) == 60*86400, "period clamp high");
Palette p;
check(ColorFor(604800*2, p) == p.green && ColorFor(604800, p) == p.green, "green at 7d+");
check(ColorFor(86400, p) == p.amber, "amber at 1d");
check(ColorFor(3600, p) == p.red && ColorFor(10, p) == p.red, "red at 1h-");
check(GetGValue(ColorFor(3*86400, p)) != GetGValue(p.green), "blends between 7d and 1d");
check(IsUrgent(3599) && !IsUrgent(3600), "urgent boundary");
check(FormatRemaining(3*86400 + 14*3600 + 59) == L"3天 14小时", "format days");
check(FormatRemaining(5*3600 + 42*60 + 17) == L"05:42:17", "format clock");
check(FormatRemaining(86399) == L"23:59:59", "format just under a day");
```

- [ ] **Step 2: 构建并运行，确认编译失败**
  Run: `& "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" tests\ScheduleTests.vcxproj /p:Configuration=Release /p:Platform=x64 /p:OutDir=$PWD\tests\bin\ /v:minimal /nologo`
  Expected: 编译错误 `BoardQuota.hpp` 不存在。
- [ ] **Step 3: 实现 `src/BoardQuota.hpp`**（按上面的 Interfaces；`FormatResetAt` 用 `localtime_s`，周几用 `L"周日周一…"` 表）。
- [ ] **Step 4: 重新构建运行** `tests\bin\ScheduleTests.exe`（设 `POGGET_BOARD_DATA_DIR=tests\regression-model`），Expected: 输出含 `0 failures`。
- [ ] **Step 5: 修 build.cmd 文件名**，备份快照 T1。

---

### Task 2: 设置持久化与旧数据迁移

**Files:**
- Modify: `src/BoardModel.hpp`（`BoardSettings`）、`src/BoardModel.cpp`（`Defaults()`）
- Modify: `src/BoardStore.cpp`（`Load` 228–300 段、`SaveSettings` 439 起、`ReloadSettingsFromDisk` 670 起）
- Test: `tests/ScheduleTests.cpp`

**Interfaces:**
- Consumes: `BoardQuota::Timer`, `BoardQuota::Palette`
- Produces（`BoardSettings` 新字段）：
  - `std::vector<BoardQuota::Timer> quotas;`
  - `std::wstring quotaGreen = L"#1E8E3E", quotaAmber = L"#F9AB00", quotaRed = L"#D93025";`
  - `int styleVersion = 2;`（旧文件读不到时视为 1）
  - `BoardQuota::Palette QuotaPalette() const;`（解析三色，失败回落默认）
- `.vina` 结构：根下 `Quota_0{ id, name, anchor, periodDays, enabled }`…（仿 `Source_` 写法，上限 12 条），以及 `quotaGreen/quotaAmber/quotaRed/styleVersion` 根键。`anchor` 以字符串十进制保存，避免 int 截断（`RootNumber` 若为 32 位）。

- [ ] **Step 1: 写失败测试**（在隔离目录 `tests\migration-quota` 下）
  - 写一份只含 `windowH=560`、`accent="#EB9B91"`、无 `styleVersion` 的旧 `Board.vina`（可复用 BoardStore 先 Save 再手改字段的方式，或直接构造 BoardStore 后 `Settings().styleVersion=1; accent=…; quotas.clear(); SaveSettings()`），重新 `Load()` 后：
    - `check(s.quotas.size()==2 && s.quotas[0].name==L"GPT" && s.quotas[1].name==L"Gemini", "legacy gets default quotas")`
    - `check(s.accent==L"#0B57D0", "pink accent migrated")`
    - `check(s.windowH>=620, "height bumped")`
    - `check(s.styleVersion==2, "style version stamped")`
  - 再把 `windowH` 设为 500、`quotas` 清空后 Save 再 Load：`check(s.windowH==500 && s.quotas.empty(), "legacy migration once")`（迁移只在 styleVersion<2 时发生，用户主动删光条目要尊重）。
  - 往返：设一条 `{id:"q1", name:"Claude", anchor:1'900'000'000, periodDays:5}` 保存再载入，逐字段相等 → `"quota roundtrip"`；`anchor` 要求精确到秒。
  - 非粉色自定义 accent（如 `#00AA88`）迁移后保持不变 → `"custom accent kept"`。
- [ ] **Step 2: 运行确认失败。**
- [ ] **Step 3: 实现**：`Defaults()` 填 GPT/Gemini（`anchor = NowUnix()`，id 用 `NewId(L"q")`）；`Load` 读取 `Quota_*`，若 `styleVersion<2` 执行三项迁移并 `SaveSettings()`；`SaveSettings` 写全部新键；`ReloadSettingsFromDisk` 同步读取 quotas 与颜色。
- [ ] **Step 4: 运行通过**（`0 failures`），再跑 `tests\Verify-Board.ps1 -Binary x64\Release\BNUZ公告待办.exe`（需先 `build.cmd`），Expected: 末行 `日期／贴边／存储兼容／现有离线回归全部通过`。
- [ ] **Step 5:** 备份快照 T2。

---

### Task 3: 主题令牌

**Files:**
- Modify: `src/Theme.hpp`

**Interfaces:**
- Produces（`namespace BoardTheme`，旧名保留但改值，保证现有代码直接编译）：
  - 新令牌：`kSurface #FFFFFF`、`kSurfaceContainer #F0F4F9`、`kSurfaceContainerHigh #E9EEF6`、`kPrimary #0B57D0`、`kPrimaryContainer #D3E3FD`、`kOnPrimaryContainer #041E49`、`kOnSurface #1F1F1F`、`kOnSurfaceVariant #444746`、`kOutlineVariant #C4C7C5`、`kError #B3261E`
  - 旧名映射：`kTitleBar=kSurface`、`kContentBg=kSurfaceContainer`、`kContentBgAlt=kSurfaceContainerHigh`、`kSeparator=kOutlineVariant`、`kCardBg=kSurface`、`kCardBgHover=Blend(kSurface,kOnSurface,0.08f)` 的常量值、`kCardBorder=kSurface`（等于无描边）、`kTextPrimary=kOnSurface`、`kTextSecondary/kTextMuted=kOnSurfaceVariant`、`kAccent=kPrimary`、`kDanger=kError`
  - `kCornerRad=16`、`kCardRad=12`、`kStateHover=0.08f`、`kStatePressed=0.12f`、`kQuotaStripH=64`
  - `kFontNum = L"Segoe UI Variable"`
  - `AccentInk(accent)`：若 accent==kPrimary 直接返回 kPrimary，否则保持原混色逻辑。
- [ ] **Step 1:** 改 `Theme.hpp`；`BoardModel::BoardSettings` 默认 `windowH=620`、`accent=L"#0B57D0"`；`BoardStore.cpp:298` 的兜底色同步改为 `#0B57D0`。
- [ ] **Step 2:** `build.cmd Release`，Expected: `0 个错误`。
- [ ] **Step 3:** 用隔离数据目录启动产物，`tests\Inspect-Board.ps1 -Mode Shot -OutputPath tests\restyle-t3.png`（参数以脚本现有 Mode 为准）截图，确认整体已变为浅蓝灰底 + 蓝色强调、无崩溃。
- [ ] **Step 4:** 备份快照 T3。

---

### Task 4: 标题栏与页签重绘

**Files:**
- Modify: `src/BoardWindow.cpp` `PaintMain`（858–928 段）及 `DrawBoardTitle`（在同文件内，搜索定义）

**Interfaces:**
- Consumes: Task 3 令牌
- Produces: `PaintMain` 内局部变量 `stripTop = kTitleH`、`tabsTop = kTitleH + stripH`（Task 6 填 `stripH`，本任务先恒为 0）

- [ ] **Step 1:** 标题栏：surface 底；左侧去掉粉色胶囊，改为 20px 圆形 primary 图标点 + 「BNUZ公告待办」15px Medium onSurface；右侧 ◆ ▣ ✕ 改为 onSurfaceVariant，鼠标悬停时画 32px 圆形 state layer（hover 状态取自已有 ClickCatcher 的 `IsHoverd`，若无则在 ClickCatcher 里加 `bool hovered`）。
- [ ] **Step 2:** 页签：轨道为 surfaceContainerHigh 胶囊（高 36，左右 16 边距）；选中段 primaryContainer 胶囊 + kOnPrimaryContainer SemiBold 文字；未读数为 primary 底白字 18px 胶囊徽标；去掉底部分隔线。
- [ ] **Step 3:** 构建 + 截图 `tests\restyle-t4.png`，检查：页签点击热区仍与绘制对齐（点两个页签各一次都能切换）、标题栏拖动仍可用、◆ 切换仍生效。
- [ ] **Step 4:** 备份快照 T4。

---

### Task 5: 列表与输入区重绘

**Files:**
- Modify: `src/BoardControls.cpp`（`BoardButton::CreateCtl`、`AnnounceListCtl::Paint`、`TodoListCtl::Paint`）
- Modify: `src/UiTodoTab.cpp`（视图切换、已完成开关、输入栏、日期/今天/明天/清已完成按钮）
- Modify: `src/UiAnnounceTab.cpp`（状态行、全部已读/刷新按钮）

- [ ] **Step 1: 待办卡片**：surface 底、12 圆角、无描边；悬停叠 8% onSurface。复选框 20px 圆环（onSurfaceVariant 2px），完成态 primary 实心 + 白色 ✓，文字 onSurfaceVariant 并加删除线（用 `DWRITE` 的 `SetStrikethrough`，若 BoardText 不支持则在文字中线画 1px 线）。分组标题去掉竖条，改为 13px SemiBold：逾期 = error 色，其余 = primary。
- [ ] **Step 2: 公告卡片**：分类为 primaryContainer 底 kOnPrimaryContainer 字的 tonal chip；标题 14px Medium onSurface；日期 12px onSurfaceVariant；新公告圆点 8px primary。
- [ ] **Step 3: 控件**：清单/时间线/月历 = 分段 chip（选中 primaryContainer）；「已完成 N」= outline chip（1px outlineVariant）；输入框 = surfaceContainerHigh 胶囊，无描边，聚焦时 2px primary 描边；「添加」= primary 实心胶囊白字；日期/今天/明天/清已完成 = tonal chip；公告页「全部已读」= tonal 胶囊、「刷新」= 文本按钮 primary 字。
- [ ] **Step 4:** 月历：今天为 primary 实心圆白字，选中日为 primaryContainer 圆；计数角标改 primary。
- [ ] **Step 5:** 构建 + 用 `tests\ui-fixture.vina` 数据目录截图两页签 `tests\restyle-t5-todo.png` / `restyle-t5-announce.png`；跑 `tests\Verify-Interaction.ps1`，Expected: 脚本原有通过输出。
- [ ] **Step 6:** 备份快照 T5。

---

### Task 6: 额度条 `UiQuotaStrip`

**Files:**
- Create: `src/UiQuotaStrip.hpp`、`src/UiQuotaStrip.cpp`
- Modify: `src/BoardUi.cpp`（在 `UiTodoTab.cpp` 后 `#include "UiQuotaStrip.cpp"`）
- Modify: `src/BoardWindow.hpp`（成员 `UiQuotaStrip quota_;`）、`src/BoardWindow.cpp`（`PaintMain`、`WM_MOUSEWHEEL` 派发）

**Interfaces:**
- Consumes: `BoardQuota::*`、`BoardSettings::quotas / QuotaPalette()`、Task 3 令牌
- Produces:
  - `class UiQuotaStrip { public: int Height() const; /* 恒为 kQuotaStripH */ void Layout(int x,int y,int w); void Paint(HWND, HRT, D2DVertexUIPanel* panel, const std::vector<BoardQuota::Timer>&, const BoardQuota::Palette&, int64_t now, float pulse /*0..1*/); bool Wheel(int px,int py,int notches); std::function<void(int index)> onEdit; /* -1 = 新增 */ std::function<void(int index)> onReset; };`（panel 类型以 `UiTodoTab::Paint` 现有签名为准）
- 卡片布局：左右 16 边距、卡间距 8；可见卡宽 = max(120, (w-32-8·(n-1)-36)/n)，末尾 28px 圆形「+」按钮；内容超宽时 `Wheel` 横向滚动。
- 卡片绘制：底 = `Blend(kSurface, color, 0.12f)`，12 圆角；左上 8px 圆点(color) + 名称 12px Medium onSurface；中间剩余时间 20px SemiBold `kFontNum`，颜色 = `Blend(color, kOnSurface, 0.15f)`；底行 `FormatResetAt` 11px onSurfaceVariant + 右侧 20px 「↻」热区。urgent 时整卡 alpha = 0.55 + 0.45·pulse。
- 0 条时：整条显示一个 surfaceContainerHigh 胶囊「＋ 添加额度提醒」，点击 `onEdit(-1)`。
- 只显示 `enabled==true` 的条目；index 指 `quotas` 原始下标。

- [ ] **Step 1:** 实现 `UiQuotaStrip`，热区用现有 `ClickCatcher`（每帧 Add，常驻 shared_ptr 池）。
- [ ] **Step 2:** `PaintMain`：`stripH = quota_.Height()`，在标题栏后画额度条，页签与内容区整体下移 `stripH`；`onReset` = 该条 `anchor = NowUnix()` → `SaveSettings()` → `Refresh`；`onEdit` 暂时接空实现（Task 8 接弹窗）。
- [ ] **Step 3:** `WM_MOUSEWHEEL` 先问 `quota_.Wheel`，再走原列表派发。
- [ ] **Step 4:** 构建；用三组隔离数据截图：默认两条、0 条、5 条（含一条 anchor 设为「30 分钟后重置」、一条「20 小时后」、一条「6 天后」），文件 `tests\quota-default.png / quota-empty.png / quota-many.png`，目检颜色绿/橙/红正确、5 条可滚动。
- [ ] **Step 5:** 点击 ↻，确认 `Board.vina` 中对应 `anchor` 变为当前时间、卡片回到绿色。
- [ ] **Step 6:** 备份快照 T6。

---

### Task 7: 刷新节奏与呼吸动画

**Files:**
- Modify: `src/BoardWindow.hpp`（`kQuotaPulseTimerId = 0xB0A6`、`bool pulseRunning_`、`ULONGLONG pulseStart_`、`void SyncQuotaPulse()`、`float QuotaPulse() const`）
- Modify: `src/BoardWindow.cpp`（`TickMaintenance` 1180 段、`WM_TIMER` 分派 419 段、`SetDockCollapsed`、`ToggleVisible`、`SyncFullscreenSuppression` 末尾）

- [ ] **Step 1:** `TickMaintenance`（已每秒触发）：任一启用条目 `IsUnderDay` → 每秒 `Refresh`；否则保持原「换分钟才重绘」。每次调用末尾 `SyncQuotaPulse()`。
- [ ] **Step 2:** `SyncQuotaPulse()`：条件 = 有 `IsUrgent` 条目 && `visible_` && `!collapsed_` && `!dockAnimating_` && `!fullscreenSuppressed_` && 系统 `SPI_GETCLIENTAREAANIMATION` 为真。满足且未运行 → `SetTimer(kQuotaPulseTimerId, 33)`；不满足且在运行 → `KillTimer`。在 `SetDockCollapsed`、`ToggleVisible`、全屏状态变化处也调用一次。
- [ ] **Step 3:** `QuotaPulse()` = `0.5 + 0.5·cos(2π·(elapsedMs % 1600)/1600)`；未运行时返回 1。`WM_TIMER kQuotaPulseTimerId` 只 `InvalidateRect`。
- [ ] **Step 4:** 手测（隔离数据，一条设为 30 分钟后重置）：展开时卡片呼吸；贴边收起后用任务管理器观察 CPU ≈ 0%；托盘隐藏同样；关闭系统「动画效果」后不再呼吸但仍为红色。
- [ ] **Step 5:** 跑 `tests\Verify-Animation.ps1 -Edge Top -RequireSmooth`，Expected: 原有通过输出（确认额度条没拖慢贴边动画）。
- [ ] **Step 6:** 备份快照 T7。

---

### Task 8: 额度编辑弹窗

**Files:**
- Create: `src/BoardQuotaDialog.hpp`
- Modify: `src/BoardWindow.cpp`（接 `quota_.onEdit`）

**Interfaces:**
- Produces: `namespace BoardQuotaDialog { bool Show(HWND owner, std::vector<BoardQuota::Timer>& items, int selectIndex /* -1 = 新增一条并选中 */); }` 返回 true 表示确定且 items 已被替换。
- 实现方式同 `BoardDatePicker::Show`（临时窗口类 `Pogget.Board.QuotaEditor`、模态消息循环、按 DPI 缩放、Esc 取消）。
- 布局（逻辑 px，窗口 520×340，标题「额度提醒」）：
  - 左 170 宽：`LISTBOX` 条目列表；下方「新增」「删除」「↑」「↓」四个按钮。
  - 右：名称 `EDIT`（最多 16 字）；「下次重置」`DATETIMEPICK`（日期，`yyyy-MM-dd`）+ `DATETIMEPICK`（时间，`HH:mm`，`DTS_UPDOWN`）；「周期（天）」`EDIT` + `UPDOWN`（1–60）；「启用」复选框；「从现在开始计时」按钮（把下次重置设为 now + 周期）。
  - 底部「取消」「确定」。
- 行为：切换列表项前把右侧字段写回暂存副本；确定时对每条做 `anchor = AnchorFromNextReset(nextReset, periodDays)`；名称为空 → `L"未命名"`；周期越界夹到 1–60；条目上限 12（到上限禁用「新增」）。取消不修改 items。

- [ ] **Step 1:** 实现 `BoardQuotaDialog.hpp`。
- [ ] **Step 2:** `onEdit(i)`：复制 `quotas` → `Show(hwnd_, copy, i)` → true 时写回 `Settings().quotas` 并 `SaveSettings()`、`Refresh`。弹窗期间调用 `menuOpen_ = true` 以暂停贴边收起（与日期弹窗现有做法一致，参照 `UiTodoTab.cpp:113` 附近）。
- [ ] **Step 3:** 手测：新增 Claude（周期 5 天、明天 08:00）→ 确定 → 卡片显示「明天 08:00」；改 GPT 名称和时间 → 生效；删除 → 卡片消失；取消 → 无变化；重启程序后全部保留。
- [ ] **Step 4:** 若 `tests\Verify-Dialog.ps1` 可参数化目标窗口类，补一条打开/取消额度弹窗的检查；否则记录手测结果到 `tests\quota-dialog-manual.txt`。
- [ ] **Step 5:** 备份快照 T8。

---

### Task 9: 收尾验证与部署

**Files:**
- Modify: `README.md`（顶部新增「2026-12 Google 风改版与额度倒计时」小节：外观、额度条用法、`.vina` 新键说明）

- [ ] **Step 1:** `build.cmd Release` 全量构建，0 错误；`tests\Verify-Board.ps1 -Binary x64\Release\BNUZ公告待办.exe` 全部通过；`ScheduleTests` `0 failures`。
- [ ] **Step 2:** 生成新旧对比图：旧图 `tests\animation-full.png`，新图 `tests\restyle-final-todo.png`、`restyle-final-announce.png`，交给主人确认外观。
- [ ] **Step 3:** **先问主人**再退出正在运行的 `BNUZ公告待办.exe`，启动新产物，确认真实数据目录中待办、已读状态、窗口位置都在，GPT/Gemini 两条已生成。
- [ ] **Step 4:** 更新 README，备份快照 Final。
