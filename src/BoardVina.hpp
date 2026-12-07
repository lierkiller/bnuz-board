// BoardVina.hpp - VinaUI 接入层（只允许被 BoardUi.cpp 这一个编译单元包含！）
//
// VinaUI 的头文件里有全局变量定义（gScale、m_pD2DFactory、vinaWinMap、pRts…），
// 被两个编译单元包含就会 LNK2005。详见 BoardPch.hpp 顶部的说明。
//
// 这里按固定顺序把 VinaUI 拉进来，并补上它自己缺的两样东西：
//   1) 不带 std:: 的 min/max —— VertexUI.Colors.h:429 和 VertexUI.Panel.h:1527
//      用的是 min(255, x)，而 MSVC 的 <algorithm> 不保证把名字带进全局命名空间。
//   2) IDI_VINAAPP —— VinaWindow::InitTrayIcon 硬编码用这个 ID 取托盘图标，
//      但 VinaUI 没把自己的 Resource.h 带进来。
#pragma once

#include "BoardPch.hpp"

#include <d2d1.h>
#include <d2d1_1.h>       // 补 D2D1.1 类型（VertexUI.Panel.h 用到 ID2D1DeviceContext）
#include <d2d1_1helper.h>

// (1) 给 VinaUI 里不带 std:: 的 min/max 调用兜底。
//     用内联函数而不是宏，所以 std::min(...) 那种写法完全不受影响。
namespace board_compat {
    template <typename T> inline T min(const T& a, const T& b) { return (std::min)(a, b); }
    template <typename T> inline T max(const T& a, const T& b) { return (std::max)(a, b); }
}
using board_compat::min;
using board_compat::max;

// (2) 托盘图标 ID
#ifndef IDI_VINAAPP
#define IDI_VINAAPP 107
#endif

// (3) VinaUI 本体
#include <VinaCommonCtls.hpp>   // 控件库（内部会带进 VertexUI.Panel / Window）
#include <VinaWindow.hpp>       // 窗口
#include "LegacyUtils.hpp"      // VuiMeasureStringWidth（文字宽度测量）
