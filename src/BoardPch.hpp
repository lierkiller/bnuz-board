// BoardPch.hpp - 基础环境（不包含 VinaUI）
//
// 【为什么这个文件里绝对不能 include VinaUI】
// VinaUI 是"头文件库"，但它在头里**定义全局变量**：
//     double gScale;  ID2D1Factory* m_pD2DFactory;  std::unordered_map<...> pRts;  ...
// 一旦被两个以上的编译单元包含，链接期就是满屏 LNK2005。
// VinaUI 官方的 VinaApp.vcxproj 之所以没事，是因为它只有 VinaApp.cpp 一个编译单元。
//
// 所以本项目的分身办法是：把**所有碰 VinaUI 的代码**合并进唯一的 BoardUi.cpp
// （见该文件顶部的说明），其余 .cpp（BoardModel / BoardStore / AnnounceFeed）
// 一律不碰 VinaUI。这个头就只负责"纯净的"基础环境。
//
// 这里解决两件事：
//   1) Direct2D 版本：VertexUI.Panel.h 用到 ID2D1DeviceContext，其实按 D2D1.1 写的。
//      必须在 Windows.h 之前定好 _WIN32_WINNT / NTDDI_VERSION，再显式补 d2d1_1.h。
//   2) min/max 宏：PoggetCore 的 vui.parser.basic.hpp 里有
//      std::numeric_limits<int>::min() / ::max()。只要 min/max 还是 Windows 的 C 宏，
//      ::min() 就会被展开掉。所以这里一律清掉宏。
#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000000
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <Windows.h>

// Windows / CRT 留下的 C 风格 min/max 宏，清干净
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <algorithm>
#include <any>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>       // VinaStorageValue 是 std::variant
#include <vector>

// PoggetCore 的持久化引擎（本体同款 .vina 读写）。
// 用带目录的写法，避免跟 VinaUI\VertexUI\vui.parser 下那份同名文件撞车。
// 必须在 min/max 宏清干净之后引入 —— 它里面有 std::numeric_limits<int>::min()。
#include "Storage/VinaStorage.hpp"
