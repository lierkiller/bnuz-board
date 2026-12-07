// resource.h - 资源 ID
// 跟 VinaUI\Resource.h 保持一样的命名，方便对照本体。
#pragma once

#define IDS_APP_TITLE       103

#define IDR_MAINFRAME       128
#define IDD_VINAAPP_DIALOG  102
#define IDD_ABOUTBOX        103
#define IDM_ABOUT           104
#define IDM_EXIT            105
#define IDI_BOARDAPP        107
// VinaUI 的 VinaWindow::InitTrayIcon 内部硬编码用 IDI_VINAAPP 取图标（VinaWindow.hpp:872）。
// 我们只有一个图标，直接给同一个数值，不依赖宏的求值顺序。
#define IDI_VINAAPP         107
#define IDI_SMALL           108
#define IDC_VINAAPP         109
#define IDC_MYICON          2
#define IDF_FONTAWESOME     111

#define IDR_NEKO_IDLE       201
#define IDR_NEKO_GRIN       202
#define IDR_NEKO_EAT        203
#define IDR_NEKO_WAIT       204
#define IDR_NEKO_XD         205

#ifndef IDC_STATIC
#define IDC_STATIC          -1
#endif
