// BoardUi.cpp - 全部 UI 代码的唯一编译单元
//
// 【为什么要把几个 .cpp 合并成一个】
// VinaUI 是头文件库，但头里有全局变量定义（gScale / m_pD2DFactory / vinaWinMap / pRts …）。
// 一旦有两个以上的 .cpp 包含它，链接期就会刷满 LNK2005 "已经在 xxx.obj 中定义"。
// VinaUI 自己的 VinaApp.vcxproj 只有 VinaApp.cpp 一个编译单元，所以从没暴露这个问题。
//
// 应对方式：把所有碰 VinaUI 的实现文件在这里 include 进来，合成一个编译单元。
// VinaUI 官方模板也是这个路子（它的 vui.parser 也是把 parser 实现在头里，只留一个 main.cpp）。
//
// 不碰 VinaUI 的三个文件仍然单独编译，保持接口清爽：
//   BoardModel.cpp / BoardStore.cpp / AnnounceFeed.cpp
//
// 顺序有讲究：BoardVina.hpp 必须先于任何用到 VinaUI 的头，它是唯一接入点。
#include "BoardVina.hpp"
#include "BoardResource.h"

// ---- UI 实现（每个文件顶部都自带 BoardPch.hpp，有 include guard，重复包含无副作用）----
#include "BoardControls.cpp"    // 自绘列表控件
#include "UiAnnounceTab.cpp"    // 公告页
#include "UiTodoTab.cpp"        // 待办页
#include "UiQuotaStrip.cpp"     // 常驻额度倒计时横带
#include "UiNekoWidget.cpp"     // 右下角悬浮异瞳猫猫挂件
#include "BoardWindow.cpp"      // 主窗口
#include "App.cpp"              // wWinMain 入口
