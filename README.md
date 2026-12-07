# BNUZ公告待办

> 给 [Pogget](https://pogget.vilinko.com) 配的轻量伴侣程序。**不改动 Pogget 本体任何文件。**
> 原生 C++ 单文件程序，零额外运行时依赖（只用 Windows 自带组件）。

## Google 浅色风格与 AI 额度倒计时（2026-12-07 升级）

- **Material 3 / Google 浅色改版**：白底 `#FFFFFF` 顶部 + 浅蓝灰 `#F0F4F9` 内容底色 + Google 蓝 `#0B57D0` 主色，卡片无描边、胶囊页签/按钮/输入框、Google Tasks 式圆形复选框。旧配置里的默认粉色 `#EB9B91` 首次启动会自动迁移为 Google 蓝（自定义强调色保持不变），默认窗口高度由 560 补齐至 620。
- **常驻 AI 额度重置倒计时**：标题栏下方、页签上方常驻一条 64px 横带，默认内置 **GPT** 与 **Gemini**（7 天周期），切页签始终可见；超过 3 条时支持滚轮横向滚动，0 条时显示「＋ 添加额度提醒」。
- **颜色随紧迫度连续渐变**：≥7 天绿色 `#1E8E3E` → 1 天橙黄 `#F9AB00` → 1 小时红色 `#D93025`（对数平滑过渡）；剩余不到 1 天切换为 `HH:MM:SS` 每秒刷新；最后 1 小时开启红色呼吸提醒（窗口隐藏、贴边收起、全屏避让或系统关闭动画时自动停表不耗电）。
- **自定义与快捷操作**：点击卡片或右侧「+」打开原生编辑弹窗，可自由增删改排序（最多 12 条）、设置下次重置日期时刻与周期天数（1–60 天）或点「从现在开始计时」；点击卡片右下角 **↻** 可一键标记「已重置」并从当前时刻重新计时。
- **配置新键（`Board.vina`）**：`styleVersion`、`Quota_00`…`Quota_11`（含 `id`/`name`/`anchor`/`periodDays`/`enabled`），以及可覆写的三色 `quotaGreen` / `quotaAmber` / `quotaRed`。

## 日期安排与贴边隐藏（2026-10-31 升级）

- 待办顶部切换 **清单／时间线／月历**。时间线按逾期、今天、未来、未安排分组，按截止日期和时刻排列。
- 点击底部 **日期** 选择新待办的截止日期；勾选「全天」可省略时刻。已有任务悬停后，点击右侧 **日** 改期。
- 月历可切换月份；点击日期查看当天任务，底部新增直接归入所选日期。日格右下角显示未完成数量，最多显示「9+」。
- 顶部 **已完成** 展开／折叠已完成项；原有未设置日期的任务自动归入「未安排」。所有视图共用同一份数据。
- 拖动标题栏到屏幕 **左／右／上** 边缘，18 像素范围内吸附。鼠标离开约 0.8 秒后收成 8 像素细条；悬停等待门槛40毫秒（由100毫秒检测周期唤起）或直接点击展开，拖离边缘解除吸附。
- 展开约 **120 毫秒**、收起约 **160 毫秒**，以缓动滑出／滑回；文字和卡片保持原尺寸，收起中重新靠近可以接续反向展开。按当前屏幕 60—240Hz 选择动画更新间隔，使用高精度等待计时器和单调时钟，避免旧时钟约 15 毫秒的进度阶梯。仅动画期间启动，结束、关闭或进入全屏时取消并释放；最多挂起一条绘制消息，界面繁忙时不积压旧帧；遵循 Windows 的界面动画开关。240Hz 屏幕细采样验证可用 `tests/Verify-Animation.ps1 -Edge Top -RequireSmooth`。
- 输入和日期弹窗、托盘菜单操作期间暂停收起；托盘右键 **贴边自动隐藏** 可开关。贴边遵循原来的桌面层／置顶设置，只有边条实际露出时才响应悬停。当前屏幕有前台全屏应用时自动收起并暂停置顶和唤出，退出全屏后恢复设置；启动时也不会自动浮到其他窗口上方。托盘手动唤出桌面层看板时临时显示，约 2.5 秒后恢复桌面层。
- 日历按本地日历日期保存（1970—2099 年），全天任务直到日期结束才逾期。具体时刻按分钟计算；不包含系统闹钟提醒或重复任务。

空闲时按需绘制；列表随数据版本更新，文字格式缓存最多 32 项。公告后台抓取，单源总时限 15 秒，关闭窗口会取消正在进行的抓取。收起的内容不会溢到相邻显示器。

设置新增 `edgeHide`、`todoView`（0 清单、1 时间线、2 月历）、`showCompleted`；待办新增 `dueDate` 与 `dueMinute`（-1 表示全天）。旧数据兼容。

离线回归入口：`tests/Verify-Board.ps1`，日期／贴边／兼容测试：`tests/ScheduleTests.vcxproj`，本地 HTTP 成功／超时／取消测试：`tests/FeedTests.vcxproj`。层级回归：`tests/Verify-Layer.ps1`，`-Pinned` 检查主动置顶设置，`-CheckFullscreen` 需要桌面允许测试窗口成为前台。独占全屏使用 Windows 的 [SHQueryUserNotificationState](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shqueryusernotificationstate) 状态识别，无边框全屏补充检查前台客户区；检测结果短暂缓存，复用现有定时器。UI 回归使用专用测试目录，不能指向真实数据。

---

## 它做什么

| 页签 | 功能 |
|---|---|
| **公告** | 每 6 小时自动抓一次[北师大珠海校区教务部·通知公告](https://jwb.bnuzh.edu.cn/tzgg/index.htm)，新公告进列表；点一下＝用默认浏览器打开原文 + 标记已读（已读的不再出现；ID 进去重表，永不再弹）。带"全部已读"和"刷新"。 |
| **待办** | 支持清单、截止时间线和月历；底部回车添加，选择日期安排任务，勾选完成，悬停改期或删除，已完成可折叠。 |

两个页签都可以**直接改文件**：数据是明文 `.vina`，记事本可编辑。

## 窗口行为（跟本体收纳盒一致）

默认是**桌面层**模式 —— 就像桌面上的一张便签：

- **待在桌面上**，普通窗口（浏览器等）会把它盖住，不会永远霸在最上面
- **不进 Alt-Tab、不显示在任务栏**（`WS_EX_TOOLWINDOW`）
- **点它不会把当前程序切走**（`WS_EX_NOACTIVATE` + `WM_MOUSEACTIVATE` → `MA_NOACTIVATE`）
- **可以直接拖动**：按住标题栏（右侧三个图标以外的区域）拖
- 被别的窗口盖住时，**点托盘图标左键**可把它临时浮到最上面

想改成"永远置顶的浮层"？把 `Board.vina` 里 `desktopLayer` 改成 `false`，或者点标题栏的 ◆ 图标切换。

### 标题栏三个图标

| 图标 | 作用 |
|---|---|
| **◆** 菱形 | **切换窗口层级**。粉色 = 桌面层（默认）；白色 = 永远置顶浮层。切换后会写回 `Board.vina` |
| **▣** 方块 | 打开数据文件夹（`%APPDATA%\Vilinko\PoggetBoard\`） |
| **✕** | 退出程序 |

> 标题胶囊左边那颗粉色圆点只是装饰（照抄本体标题胶囊的样式），点它没反应。

### 托盘图标

- **左键** —— 呼出 / 临时浮到最上面（被别的东西盖住时用）
- **右键** —— 弹出菜单：

  ```
  隐藏看板 / 显示看板
  ─────────────
  ✓ 开机自动启动
  打开数据文件夹
  ─────────────
  退出 BNUZ公告待办
  ```

---

## 开机自启

托盘右键菜单里的 **「开机自动启动」** 打勾即可，走的还是标准位置：

```
HKCU\Software\Microsoft\Windows\CurrentVersion\Run
    PoggetBoard = "…\BNUZ公告待办.exe"
```

只写当前用户，**不需要管理员权限**，也不会动任何系统目录。

`Board.vina` 里的 `autoStart` 和注册表是**双向同步**的：每次启动时会核对一遍 ——
设置开着就重写一遍注册表项（顺便修正 exe 被挪走之后的旧路径），
设置关着但注册表有残留就清掉。所以直接改配置文件也有效。

---

## 状态保存与"意外关闭恢复"

**没有"退出时才保存"这回事** —— 所有改动都是**当场落盘**的，所以断电、蓝屏、
任务管理器强杀都不会丢：

| 内容 | 存哪儿 | 什么时候写 |
|---|---|---|
| 待办（增 / 勾 / 删） | `Data.vina` | 每次改动立刻写 |
| 公告未读列表、"已读"去重表 | `Data.vina` | 每次抓取 / 点开公告时立刻写 |
| 窗口位置 | `Board.vina` | 拖完松手就写 |
| 当前页签 / 层级模式 / 透明度 / 强调色 | `Board.vina` | 每次改动立刻写 |

重启后会自动回到：**原来的位置、原来的页签、原来的层级模式、待办和未读一条不少。**

`Data.vina` / `Board.vina` 都带一份 `.bak`，主文件损坏时 `VinaStorage` 会自动回退。

**窗口位置的还原规则**（这块特意做细了）：

- 只要还有至少 **120×40** 露在**某个**显示器的工作区里 → **原样恢复，一个像素都不挪**
  （所以把窗口拖出去一点点、或者放到副屏，重启后都还在原地）
- 完全够不着了（换了分辨率 / 拔了副屏 / 拖到屏幕外）→ 退回默认位置（主屏右上角）
- 早期版本是"无条件夹进主屏工作区"，结果**副屏直接用不了**，拖出去一点也会被拽回来

---

## 怎么跑

1. 双击 `BNUZ公告待办.exe`。窗口默认出现在桌面右上角。
2. 按住标题栏拖动到顺手的位置；位置会自动记住。
3. 托盘图标：**左键**呼出 / 临时浮到最上面；**右键**出菜单（含「开机自动启动」）。
4. 关窗口（右上角 ✕ 或托盘菜单的"退出"）退出。

> 重复双击 exe 不会开出第二个窗口 —— 有单实例锁，第二次启动只会把已有窗口叫到前面来。

### 命令行

```bat
BNUZ公告待办.exe                  正常启动
BNUZ公告待办.exe --selftest       离线自检：数据层 + 用本地样例跑一遍解析器，不联网
BNUZ公告待办.exe --selftest-live  自检并真的抓一次配置里的源
BNUZ公告待办.exe --selftest-store 数据层回归：待办增/勾/删 + 重启读写闭环
```

自检结果直接打到控制台（UTF-8），适合排查"为什么没抓到"。

### 桌面层出问题时怎么看

每次启动/切换层次都会往数据目录写一份 `layer.log`，里面有窗口样式、父子关系、
以及"窗口四角+中心各自命中哪个进程的窗口"——一眼就能看出是不是被盖住了。
界面上的异常处理不会弹窗打扰你，日志就是排查入口。

---

## ⚠️ 必须知道的一件事：校内地址

教务部的域名 `jwb.bnuzh.edu.cn` 解析到 **`172.31.8.215`**，是**校内内网地址**。

- **连着校园网**（或学校 VPN）→ 正常抓到。
- **放假回家 / 断校园网** → 抓不到。

程序对此的处理是**优雅降级**：保留已抓到的缓存，公告页底部显示 `⚠ 连接超时 · 缓存于 …`，**不清空、不崩、不白屏**。已实测。

> 想换源 / 加源？见下面的配置说明。

---

## 配置文件

数据目录：`%APPDATA%\Vilinko\PoggetBoard\`（点标题栏的 ▣ 图标直接打开）

> 为什么是这个路径：跟本体 Pogget 同父目录（本体在 `%APPDATA%\Vilinko\Pogget\`），
> 但**独立子目录，绝不碰本体的任何文件**。

| 文件 | 内容 |
|---|---|
| `Board.vina` | 设置：抓取源、间隔、窗口位置、强调色等 |
| `Data.vina` | 未读公告缓存 + 已读 ID + 待办清单 |
| `Data.vina.bak` | 自动备份（主文件损坏时程序自动回滚） |
| `refresh.trigger` | **哨兵文件**：放一个同名空文件进去，程序立刻刷新一次然后把它删掉 |

### `Board.vina` 长什么样

```text
PoggetBoardRef{
    refreshSec : 21600,          // 抓取间隔（秒）。最小 300，别刷太勤
    windowW : 440,               // 窗口逻辑像素（会乘屏幕缩放）
    windowH : 560,
    windowX : -1,                // -1 = 首次自动放到右上角
    windowY : -1,
    lastTab : 0,                 // 0=公告 1=待办
    desktopLayer : true,         // true=待在桌面层（像本体收纳盒） false=永远置顶浮层
    opacity : 88,                // 窗口不透明度百分比，40~100。100 = 完全不透明
    accent : "#EB9B91",          // 强调色，写法跟本体收纳盒的 clrtag 一致
    Source_0{                    // 公告源，可以加 Source_1 / Source_2 …
        name : "教务部",
        url : "https://jwb.bnuzh.edu.cn/tzgg/index.htm",
        enabled : true
    }
}
```

改完存盘，重开程序生效。

**透明度可以现场调**：把鼠标放到窗口上，**按住 Ctrl 滚滚轮**，一格 2%，调完自动写回 `Board.vina`。
（不按 Ctrl 就是正常滚列表。）

### `Data.vina` 长什么样

```text
PoggetBoardDataRef{
    lastFetchOk : 1790951497,
    lastFetchOk / lastFetchTry : 抓取时间戳
    lastFetchFailed : false,     // true 时界面显示离线徽标
    lastError : "",              // 失败原因短句
    Unread{                      // 只存"还没读"的
        Ann_<链接里的稳定 ID>{
            title : "【实践教学】 北京师范大学珠海校区关于…",
            link  : "https://…",
            date  : "2026-09-24",
            source: "教务部",
            firstSeen : 1790951497
        }
    },
    Todos{
        Todo_<随机 ID>{
            text : "买猫粮",
            done : false,
            created : 1790951000,
            doneAt : 0
        }
    },
    Seen{ Seen_0 : "<已读公告 ID>", … }   // 去重表，上限 400 条
}
```

### 加一个公告源

`Board.vina` 里追加一段即可（`Source_1`、`Source_2`…最多 8 个）：

```text
    Source_1{
        name : "另一个站点",
        url : "https://某站/通知列表页.htm",
        enabled : true
    }
```

列表页解析规则（按顺序尝试，不用改代码）：
1. 主规则：`<li class="line">` 里找 `<a href="…">标题</a>` + `YYYY-MM-DD` 日期。
2. 备用规则：任意 `<a href="*.htm">` 后 400 字符内出现日期；会自动拒绝带 `?` / `#` 的链接和跨站链接。

---

## 美术与代码怎么跟本体保持一致

**色值是实测的，不是猜的。** 用 `PrintWindow` 抓主人桌面上正在运行的收纳盒窗口，逐像素取样：

| 元素 | 实测值 | 用途 |
|---|---|---|
| 标题条 | `#898989` | 窗口顶栏 |
| 内容底 | `#313131` | 主背景（纯色，无渐变） |
| 标题胶囊 | 白色圆角 + 左侧强调色圆点 | `● BNUZ公告待办` |
| 卡片 | `#3A3A3A` / 悬浮 `#454545` | 列表行 |
| 强调色 | `#EB9B91` / `#BEDC96` / `#DCAAE1` | 取自本体 `clrtag`，可在 `Board.vina` 改 |
| 圆角 / 阴影 | `cornerRad 16`、`shadowBlur 16`、`alpha 0.2`、`offsetY 4` | 同本体 `DesktopContainer.vina` |

**代码同源：**
- 渲染用本体同款 **VinaUI**（Direct2D）。
- 持久化直接复用本体同款 **PoggetCore `Storage/VinaStorage`**，因此白拿原子写入、自动备份、损坏回滚。
- 数据格式就是本体的 `.vina` 语法。

**轻量：** 传输层用 Windows 自带 `WinHTTP`，解析自己手写，没有第三方库要分发。exe **928 KB**。

---

## 目录结构

```
board/
├── PoggetBoard.sln / .vcxproj     构建入口（PlatformToolset = v145）
├── build.cmd                      一键编译
├── assets/                        Font Awesome 字体（可选）+ 图标
├── tests/sample-tzgg.html         教务部列表页真实存档，供离线自检用
└── src/
    ├── BoardPch.hpp               基础环境（Windows + STL），不含 VinaUI
    ├── BoardVina.hpp              VinaUI 接入层（只允许 BoardUi.cpp 包含）
    ├── BoardUi.cpp                唯一的 UI 编译单元（原因见文件头）
    ├── Theme.hpp                  实测色值 / 圆角 / 阴影 token
    ├── BoardText.hpp              文字宽度测量（跟实际绘制字体一致）
    ├── BoardModel.hpp/.cpp        纯数据模型 + 工具函数
    ├── BoardStore.hpp/.cpp        持久化（VinaStorage 封装）
    ├── AnnounceFeed.hpp/.cpp      WinHTTP 抓取 + 列表解析
    ├── BoardControls.hpp/.cpp     自绘可滚动列表控件
    ├── UiAnnounceTab.hpp/.cpp     公告页
    ├── UiTodoTab.hpp/.cpp         待办页
    ├── BoardWindow.hpp/.cpp       主窗口（标题条 / 页签 / 定时任务）
    ├── App.cpp                    wWinMain + 自检入口
    └── BoardApp.rc / BoardResource.h
```

### 踩过的坑（都写在对应文件的注释里）

1. **VinaUI 不是多编译单元安全的** —— 它的头文件里有全局变量定义（`gScale`、`m_pD2DFactory`、`vinaWinMap`…），
   被两个 .cpp 包含就会满屏 LNK2005。所以所有碰 VinaUI 的代码合并进唯一的 `BoardUi.cpp`。
   官方 `VinaApp.vcxproj` 也只有 `VinaApp.cpp` 一个编译单元，是这个原因。
2. **`VinaStorage` 的 Proxy 赋值只认 `int` / `double` / `bool` / `std::wstring` / `float`** ——
   传 `long long`（比如时间戳直接写）会被**静默丢弃**，只打一句 warning。所以时间戳统一 `static_cast<int>`。
3. **坐标是"逻辑像素"** —— `VinaWindow` 的宽度已经是 `逻辑值 × gScale`。
   绘制要用浮点版 `D2DDrawText2`（不缩放）；用整数版 `D2DDrawText` 会被内部再除一次 `gScale`，中文会折行错位。

4. **这份 VinaUI 的 `VinaWindow::SetExtraMsg` 不生效** —— 实测注册进去的回调从来不会被调用
   （发 `WM_APP+1` 时 VinaUI 的 switch 落到 default，但那个 `extrafunc` 分支没执行）。
   所以窗口消息一律用**标准 `SetWindowLongPtrW(GWLP_WNDPROC)` 子类化**接管，见 `BoardWindow::InstallMessageHook`。

5. **桌面层不能用 VinaUI 的 `HTCAPTION` 拖动** —— 那套移动循环靠"窗口能被激活"，
   而我们是不抢焦点的桌面层窗口（`WM_MOUSEACTIVATE` 返回 `MA_NOACTIVATE`），循环不会启动。
   改自绘拖动：按下记屏幕坐标 → 移动算差值 → `SetWindowPos(..., SWP_NOZORDER)`。
   注意 `WM_MOUSEMOVE` 的 `lParam` 是窗口本地坐标，算位移必须用 `GetCursorPos()`。

6. **`VinaWindow::SetActivateFloat(true)` 会自杀** —— 它的语义是"临时浮层，失焦就 `PostQuitMessage`"。
   桌面层窗口本来就不抢焦点，一开这个，点一下别的窗口它就把自己关了。

7. **★ 自定义控件的点击会被 VinaUI 吃掉（两个叠加的坑，都踩过）**
   症状：**点第 2 条列表项，命中的却是第 1 条**（看起来像"鼠标映射错一行"）。

   **坑 A —— 按下状态在派发前被清掉。**
   `D2DVertexUIPanel::AddEvent`（`VertexUI.Control.hpp:556-563`）在把 `mouseUp` 交给控件**之前**，
   会对控件表里**每一个**控件调 `ResetClickFlag()`，而它就是 `IsPushed = false`。
   所以 `if (IsPushed && inside) { ...点击... }` **恒为假，点击 100% 不触发**。
   → 自定义控件必须**自己留一份按下状态**（`BoardListCtl::pressed_`）。
   —— 注意 VinaUI 原生控件不受影响：`VinaButton::AddEvent` 根本不看 `IsPushed`。
   这也是为什么"面板分发坏了"是假象：坏的只是**依赖 `IsPushed` 的控件**。

   **坑 B —— 绘制与命中用了不同的 Y 原点。**
   行是从 `contentTop_ - scroll_` 开始画的（`RowTop`），而 `AddEvent` 拿到的 `ly = pt.y - y`
   是"列表局部 Y"（原点在列表顶边）。直接把 `ly` 拿去比对行累计高度，**少减了 `contentTop_`、
   少加了 `scroll_`** —— 列表一滚动 S 像素，命中就整体偏 S 像素，**滚整整一行时就表现为
   "点第 2 条命中第 1 条"**。
   → 命中测试必须走 `RowAreaY(listLocalY) = listLocalY - contentTop_ + scroll_`，
   和 `RowTop()` 用同一套原点。悬浮高亮也走同一个换算，否则高亮也会错行。

8. **★ 桌面层窗口打不了字（待办输入框"写不了东西"）**
   根因：**Windows 只把 `WM_CHAR` / `WM_KEYDOWN` 发给前台窗口**，而桌面层窗口带
   `WS_EX_NOACTIVATE`、点击又返回 `MA_NOACTIVATE` → 它**永远不是前台窗口** →
   输入框点得中、光标也闪，但一个字符都收不到。

   修法（两处同时做，缺一不可）：
   - **允许激活**：`WM_MOUSEACTIVATE` 里判断"这一下是否点在输入框上"，是就
     `return MA_ACTIVATE`，并临时去掉 `WS_EX_NOACTIVATE` + `SetForegroundWindow` + `SetFocus`。
     输入结束（回车 / Esc / 点别处）再把 `WS_EX_NOACTIVATE` 还回去。
   - **键盘转发兜底**：窗口过程里直接处理 `WM_KEYDOWN`（退格/回车/Esc）和 `WM_CHAR`（字符），
     转给 `UiTodoTab::HandleKey/HandleChar`，不依赖 VinaEdit 自己那套焦点机制。

   注意 `WM_MOUSEACTIVATE` 的 `lParam` 是**屏幕坐标**（HIWORD=Y、LOWORD=X），要先 `ScreenToClient`；
   而 `WM_LBUTTONDOWN` 的 `lParam` 是**客户区坐标**，两者不一样。

9. **★ `D2DDrawText2` 在 `center == false` 时压根不设对齐 → 中文看起来是居中的**
   看它的实现：只有 `center == true` 才调 `SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER)`，
   否则**什么都不设**，于是沿用 DirectWrite 的默认排版。默认值在窄框里看不出来，
   一旦把一个短词放进宽矩形（比如待办标题放在卡片里），中文会被摆到**矩形中间** ——
   表现就是"待办文字全都居中、跟左边的复选框对不齐"。

   → 不要再直接用 `D2DDrawText2`，统一走 `BoardText::Draw()`：自己建 `IDWriteTextFormat`，
   **显式**指定 `DWRITE_TEXT_ALIGNMENT_LEADING`（需要居中的页签/角标才传 `align = true`）、
   `DWRITE_WORD_WRAPPING_NO_WRAP`、`TRIMMING` + 省略号。
   同类问题还有 `VuiMeasureStringWidth`（`LegacyUtils.hpp`）——它把字体族硬编码成 `Segoe UI`，
   跟我们实际画的字体不一致，量出来的宽度偏小，所以测量也自己写（`BoardText::MeasureW`）。

10. **★ 别用"字数 × 字号"估宽度来截断**
   早先 `FitChars()` 用 `availWidth / (fontSize * 1.06)` 估能放几个字，等于假设**每个字都是全角**。
   中文标题里夹着 `2026`、`·`、`ABC` 这类半角字符时估算严重偏小 ——
   实测标题右边白白空出一百多像素就打了省略号，一行能显示的字数少了一大截。

   → 改成 `BoardText::FitToWidth()`：整段先量一次，放得下直接返回；放不下就按平均字宽估个长度，
   再左右微调到刚好（实测 2~4 次测量收敛）。中英混排时行宽利用率肉眼可见地变好。

11. **`layer.log` 的用途与轮转** —— 桌面层窗口出问题（看不见 / 跑到别的窗口后面）时，
    这个文件里记着每次启动时的窗口矩形、`style`/`exstyle`、`WS_EX_TOPMOST`、以及动作说明。
    超过 64KB 会自动删掉重写，不会无限长大。不需要它可以直接删，程序会再建。

12. **★ 公告栏"完全滚不动"（VinaUI 的滚轮链路有两个毛病）**
    症状：公告攒了十几条，一屏只放得下 6 条，但**滚轮往下滚毫无反应**，后面的永远看不到。

    VinaUI 原本的链路是：
    `VinaWindow` 收 `WM_MOUSEWHEEL` → `NewUIPanel->SetInstantScrollDepth(-(HIWORD * 0.15))`
    → 控件在 `CreateCtl` 里自己 `GetInstantScrollDepth()` 读走。两个毛病：

    - **毛病 A：方向反了。** 滚轮**向下**时 `HIWORD = -120`，塞进 panel 的是 `+18`，
      也就是"delta > 0 = 向下滚"。而控件里写的是 `scroll_ -= delta` —— 方向整个相反。
      偏偏 `scroll_` 初值 0、一减就成负数又被 `ClampScroll()` 拉回 0，
      于是**往下滚（最自然的操作）完全没反应**，往上滚反而往下走。
    - **毛病 B：`instScrollDepth` 是共享变量**，谁先读谁消费。面板里控件一多，
      读到的未必是该滚的那个列表。

    → 干脆不走那条链路：`BoardWindow` 在 `WM_MOUSEWHEEL` 里自己算
    `notches = (short)HIWORD(wParam) / WHEEL_DELTA`（向上为正）、`ScreenToClient` 拿到光标位置，
    按**光标落在哪个列表里**派发给 `BoardListCtl::Wheel()`；吃掉了就 `InvalidateRect` 自己触发重绘。
    光标不在列表上就放行，留给 VinaUI 处理（例如 `VinaEdit` 的内部滚动）。
    每格 48px（`kNotchStep`，行高 72 → 三格两行）。

13. **★ 列表必须自己裁剪，不然滚动的"半行"会画到列表外面**
    `if (ry > listY + listH) break;` 只能拦住"整行都在列表下方"的行，
    拦不住"上半截已经跑到列表上方"的行 —— 那一行照样整张卡片画出去，
    **盖住页签栏 / 状态行 / 底部按钮条**。用户报的"卡片压住页签栏"就有这一份。

    → `Paint()` 一开头就 `ListClip clip(hdc, listX, listY, listW, listH);`
    （内部 `PushAxisAlignedClip`，RAII 保证 `Pop` 一定配对）。
    有了它，滚动时最上面那行就是规规矩矩被切一半的"滚动视口"效果。

14. **★ 标题条顶上那根 1px 白线**
    VinaUI 建窗口用的是**普通重叠窗口样式**（`WS_CAPTION | WS_BORDER | WS_THICKFRAME | WS_SYSMENU`），
    系统于是留了一条非客户区。实测本机：`GetWindowRect` 高 560、`GetClientRect` 高 **559**，
    客户区原点比窗口矩形**低 1px** —— 这 1px 不归 D2D 画，由系统用主题色刷成浅灰 `E3E3E3`，
    屏幕上就是标题条上方那根白线（浅色壁纸下特别显眼）。

    → 在消息钩子里拦 `WM_NCCALCSIZE`，`wParam` 非 0 时直接 `return 0`（= 客户区等于整个窗口矩形）。
    注意子类化是**窗口创建之后**才装上的，创建时那次 `WM_NCCALCSIZE` 已经错过了，
    所以装完钩子要补一次 `SetWindowPos(..., SWP_FRAMECHANGED)` 逼系统重算。
    修完 `GetClientRect` 就是 560，顶部那 1px 白线消失。

    **★ 但只做这一步会换成一圈更粗的"白框"，必须连边框样式一起摘掉。**
    修完顶部 1px 后，四边各冒出一圈 8px 浅灰框。原因：窗口带着 `WS_THICKFRAME`，
    而"尺寸边框"的宽度是 `SM_CXSIZEFRAME + SM_CXPADDEDBORDER = 4 + 4 = 8px`。
    客户区一旦铺满整个窗口，这圈尺寸边框就整个落在客户区最外圈，由系统画在内容之上。
    （默认 `WM_NCCALCSIZE` 时之所以只漏 1px，是因为系统把那圈切成了非客户区。）

    所以装钩子的时候顺手把边框样式摘掉：

    ```cpp
    LONG_PTR st = GetWindowLongPtrW(hwnd_, GWL_STYLE);
    st &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    SetWindowLongPtrW(hwnd_, GWL_STYLE, st);
    SetWindowPos(hwnd_, nullptr, 0,0,0,0,
                 SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    ```

    拖动和缩放本来就不靠系统边框（标题栏拖动是自绘的），所以没有副作用；
    `WS_SYSMENU` 保留，Alt+F4 仍然能关。修完四边都是"内容 → 壁纸"，一个杂色像素都没有。
    自检方法：连窗口外 6px 一起截屏，逐像素扫四条边。

15. **半透明（`opacity`）怎么做的**
    `WS_EX_LAYERED` + `SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA)`，整窗统一透明度。
    - 不用 `LWA_COLORKEY`：那是"把某个颜色抠成镂空"，跟整块半透明不是一回事，
      而且跟 `ID2D1HwndRenderTarget`（DXGI 呈现）配一起容易出怪问题。
    - `opacity = 100` 时**主动摘掉** `WS_EX_LAYERED`：分层窗口要多走一遍 DWM 合成，
      没必要白付这个开销。
    - 别用 `SetWindowLongPtr(GWL_EXSTYLE, 固定值)` 去设，必须**读-改-写** ——
      `WS_EX_NOACTIVATE` / `WS_EX_TOOLWINDOW` 也在这位上，写死会把这俩一起抹掉。
    - 数值范围夹在 40~100（`BoardStore` 读盘时夹一次，`ApplyOpacity` 再夹一次，
      防止手改配置改成透明到看不见或者超出范围）。
    - 面板是**整窗**一起变淡的，包括文字。做"毛玻璃"（背景虚化、文字实心）
      要 `SetWindowCompositionAttribute` 那套未公开接口，没走这条。

16. **★ 必须做单实例锁（不然会真的丢数据）**
    待办和"已读"平时只活在内存里，改动时才整体写回 `Data.vina`。
    **两个实例同时开着 = 两份内存副本 + 一个文件，谁后保存谁覆盖** ——
    后开的那个内存里还没有旧数据，它一保存，先开的那份待办就整批没了。

    → `wWinMain` 里 `CreateMutexW(nullptr, TRUE, L"Local\\PoggetBoard.SingleInstance")`，
    `GetLastError() == ERROR_ALREADY_EXISTS` 就用 `FindWindowW(类名)` 找回已有窗口，
    发一条 `kMsgShowYourself`（`WM_APP + 2`）让它浮出来亮相，然后自己安静退出。
    互斥体句柄**故意不释放**：进程没了锁自动没了，不需要额外清理。

17. **★ 任务栏里多出一个"别人的"图标（其实是自己）**
    症状：任务栏出现一个白底 **VΛ** 图标，看着像第三方程序；点开发现就是本程序。

    `WS_EX_TOOLWINDOW` 才是决定"不进任务栏 / 不进 Alt-Tab"的那一位。
    而它是被 `AddNoActivateStyles()` 加上的，那个函数只在**桌面层模式**里调用；
    `MakeTopMost()` 只调了 `RemoveNoActivateStyles()`（只去掉 `NOACTIVATE`）。
    于是**程序一开始就是置顶模式**（配置里 `desktopLayer = false`）时，
    `AddNoActivateStyles` 从没跑过，`TOOLWINDOW` 一直是缺的 → 任务栏里冒出一个图标。

    → `MakeTopMost()` 里显式补上 `WS_EX_TOOLWINDOW`（`NOACTIVATE` 照旧去掉，
    置顶模式要能正常点击/打字）。两种模式现在都带 `TOOLWINDOW`，都不进任务栏。

    顺带：图标原来直接用了 VinaUI 模板的 `small.ico`（就是那个 VΛ）。
    已经换成跟程序视觉一致的**深色圆角方块 + 强调色圆点**（跟标题胶囊左边那颗同款），
    9 个尺寸 16~256 打包在一个 .ico 里。

18. **★ 两种窗口层级完全反了（点"置顶"反而更贴底）**
    VinaUI 在 `WM_WINDOWPOSCHANGING` 里会按它自己的 `IsTopMost` / `IsBottom`
    **强行改写** `hwndInsertAfter`（`VinaWindow.hpp:690`，`if (IsTopMost) … else if (IsBottom) …`）。
    而 `BoardLayer::Apply()` 内部就会 `SetWindowPos` 一次，那一下同样触发
    `WM_WINDOWPOSCHANGING`。

    原来 `ApplyLayerMode()` 的顺序是「先 `Apply()`，再改 VinaUI 标志」，
    于是那次 `SetWindowPos` 用的是**上一次**的标志：

    - 切到置顶浮层时 `IsBottom` 还是 `true` → 被强行按回 `HWND_BOTTOM` → `TOPMOST` 设不上
    - 切回桌面层时 `IsTopMost` 还是 `true` → 被强行抬成 `HWND_TOPMOST` → 反而浮在最上面

    → 顺序换过来：**先** `win_->SetTopMost/SetBottom`，**再** `BoardLayer::Apply()`。

    另外 `MakeTopMost()` 还要先 `ApplyNoZOrderPin(hwnd, false)` 解掉桌面层留下的
    "不参与 z 序变更"钉子，否则桌面层那边也会给这次 `SetWindowPos` 塞 `SWP_NOZORDER`。

    自检方法：点 ◆ 来回切，每次都读 `GetWindowLong(GWL_EXSTYLE)` 看
    `WS_EX_TOPMOST` 有没有跟着模式变。

19. **★★ exe 放在 DSH 工作区里会被继承成 Low 完整性 → 一切写盘静默失败（2026-10-15 主人报的）**

    症状：窗口"**总是在最上层**"（◆ 切层级根本存不下来，所以状态和配置永远对不上）、
    点公告"**跳转浏览器失败**"（Edge 弹「现有实例正在以提升的权限运行」）、窗口位置/待办/已读
    重启即丢；`--selftest-store` 会**失败 8 项**（清一色"保存"相关）。

    **根因不在代码。** `F:\MyWorld\WorkArea` 是 DSH 沙箱的工作区，里面**所有文件都带
    `Mandatory Label\Low Mandatory Level`**，新建的文件会继承。于是
    `x64\Release\PoggetBoard.exe` 自己就是 Low → 进程以 **Low 完整性**运行 → 对 `%APPDATA%`
    （Medium）的**任何**创建/写入都是 `ERROR_ACCESS_DENIED(5)`。
    读不受影响（no-write-up 只拦写），所以界面看着一切正常，**只有"存"是死的**。

    实测证据（同一台机器，可复现）：
    - `icacls PoggetBoard.exe` → `Mandatory Label\Low Mandatory Level:(I)(NW)`，`(I)` = 从工作区继承。
    - 同一个测试 exe：**放工作区里跑 → `integrity RID = 4096 (Low)`；复制到 `C:\Windows\Temp` 再跑
      → `8192 (Medium)`**。父进程完全相同，**只差 exe 住哪** —— 说明决定因素是 exe 自己的标签，
      跟"谁启动它"无关（所以开机自启那份也一样中招）。
    - Low 进程在数据目录里 `CreateFileW` / `_wopen` / `ofstream` / `create_directories` /
      `CreateDirectoryW` / `CopyFileW` **全部失败(5)**；同样几个调用在工作区里全部成功。
    - `ShellExecuteW` 开 https 会被 Edge 拒收（IL 不匹配 → 弹「以提升的权限运行」）；
      开**本地文件夹**直接返回错误 5 —— 所以 ▣ 图标和托盘菜单里的「打开数据文件夹」也是坏的。

    修法（推荐两条都做）：

    ```bat
    icacls "...\x64\Release\PoggetBoard.exe" /setintegritylevel Medium
    ```

    - **已写进 `build.cmd`**：每次编译后自动补标签。注意标签是**继承**来的，
      **重新编译就会变回 Low** —— 这点最容易忘，症状会整套复发。
    - 或者把 exe 部署到工作区以外（例如 `D:\MyTool\PoggetBoard\`），永远不继承 Low。
      自启注册表项程序会按当前 exe 路径自己改写，不用手工改。

    ⚠️ 这个坑**不只影响本程序**：任何在 `F:\MyWorld\WorkArea` 里编译/运行的程序都会以 Low 跑，
    都写不了工作区以外的文件。

    顺带修掉的两个真 bug：
    - **保存失败完全静默**：`SaveData/SaveSettings` 只返回 false、只写 `lastError_`，界面从不显示
      → 用户只会觉得"改了没反应"。现在 `BoardStore::LastSaveFailed()` 会在**标题胶囊**里挂
      `⚠ 无法保存`，公告页状态行也会写明"改动无法保存（写盘被拒）"。
    - **`BoardLayer::IsDesktopLayerAlive()` 恒为 false**：它是早期"挂 WorkerW"方案的遗留判据
      （"没有父窗口 = 没挂上"），而现在的桌面层是 `HWND_BOTTOM` + 不抢焦点，**窗口本来就没有父窗口**
      → 重绘攒够 300 次就白重来一遍 `ApplyLayerMode()`（写盘正常后表现为 `layer.log` 被反复追加）。
      改成检查"桌面层该有的样子还在不在"：钉子还在、`WS_EX_NOACTIVATE` 在、`WS_EX_TOOLWINDOW` 在、
      没被抬成 `WS_EX_TOPMOST`、桌面宿主还在。
    - 顺手清掉 `Data.vina` 里那个**游离的根对象 `Unread{ }`**（早期版本写进去的，VinaStorage
      不认识"该有几个根"，会一直原样抄回去；现在 `Load()` 里显式 `RemoveRootObject`）。

---

## 编译

本机只有 **VS 2026 BuildTools**，所以平台工具集是 **`v145`**（VinaUI 模板里写的是 `v143`）。

```bat
build.cmd            :: Release
build.cmd Debug      :: Debug
```

或者：

```bat
msbuild PoggetBoard.sln /p:Configuration=Release /p:Platform=x64
```

**依赖**（只读引用，不改动）：
- `..\VinaUI`（EnderMo/VinaUI @ `9ae0ecc`）
- `..\PoggetCore`（EnderMo/PoggetCore @ `102fd85`，只用 `Storage/VinaStorage.hpp`）

换位置只改 `vcxproj` 里的 `<VinaUIDir>` / `<PoggetCoreDir>` 两行。

---

## 已知限制

- **公告源目前只有一个**（教务部）。加第二个站点需要按上面的规则确认页面结构。
- **没有全局快捷键**：靠托盘图标呼出/收起。要热键可以加，但需要额外注册 `RegisterHotKey`。
- **不是本体插件**：Pogget 本体源码未开源，做不到把界面"长进"本体窗口里。这个程序是独立窗口，
  但共用同一套视觉语言和同一种数据格式。
- **待办不支持拖拽排序**：排序规则固定为"未完成在前（新的在上）→ 已完成在后（新的在上）"。
- 公告只取列表页**第 1 页**（最新 20 条）。历史公告不影响"有没有新通知"的判断，没必要多抓。
