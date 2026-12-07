// BNUZ 公告待办 — Material 3 / Google 浅色主题令牌
#pragma once

#include "BoardPch.hpp"
#include <Windows.h>

namespace BoardTheme {

    // ---- Material 3 浅色核心令牌（Google 蓝基线）----
    constexpr COLORREF kSurface              = RGB(0xFF, 0xFF, 0xFF);
    constexpr COLORREF kSurfaceContainer     = RGB(0xF0, 0xF4, 0xF9);
    constexpr COLORREF kSurfaceContainerHigh = RGB(0xE9, 0xEE, 0xF6);
    constexpr COLORREF kPrimary              = RGB(0x0B, 0x57, 0xD0);
    constexpr COLORREF kPrimaryContainer     = RGB(0xD3, 0xE3, 0xFD);
    constexpr COLORREF kOnPrimaryContainer   = RGB(0x04, 0x1E, 0x49);
    constexpr COLORREF kOnSurface            = RGB(0x1F, 0x1F, 0x1F);
    constexpr COLORREF kOnSurfaceVariant     = RGB(0x44, 0x47, 0x46);
    constexpr COLORREF kOutlineVariant       = RGB(0xC4, 0xC7, 0xC5);
    constexpr COLORREF kError                = RGB(0xB3, 0x26, 0x1E);

    // ---- 兼容旧令牌名（映射到 M3 令牌）----
    constexpr COLORREF kTitleBar      = kSurface;
    constexpr COLORREF kContentBg     = kSurfaceContainer;
    constexpr COLORREF kContentBgAlt  = kSurfaceContainerHigh;
    constexpr COLORREF kSeparator     = kOutlineVariant;

    constexpr COLORREF kCardBg        = kSurface;
    constexpr COLORREF kCardBgHover   = RGB(0xED, 0xED, 0xED); // 8% onSurface on white
    constexpr COLORREF kCardBorder    = kSurface;              // 卡片无描边
    constexpr COLORREF kPillBg        = kSurface;

    constexpr COLORREF kTextPrimary   = kOnSurface;
    constexpr COLORREF kTextSecondary = kOnSurfaceVariant;
    constexpr COLORREF kTextMuted     = kOnSurfaceVariant;
    constexpr COLORREF kTextOnPill    = kOnPrimaryContainer;

    constexpr COLORREF kAccent        = kPrimary;
    constexpr COLORREF kWarn          = RGB(0xE3, 0x74, 0x00);
    constexpr COLORREF kOk            = RGB(0x1E, 0x8E, 0x3E);
    constexpr COLORREF kDanger        = kError;

    // ---- 几何与交互状态 ----
    constexpr int   kCornerRad     = 16;
    constexpr int   kCardRad       = 12;
    constexpr int   kShadowBlur    = 16;
    constexpr float kShadowAlpha   = 0.16f;
    constexpr int   kShadowOffsetY = 4;
    constexpr int   kTitleBarH     = 44;
    constexpr int   kQuotaStripH   = 64;
    constexpr int   kSideBarW      = 96;
    constexpr int   kPillH         = 26;
    constexpr int   kAccentDotR    = 6;
    constexpr float kStateHover    = 0.08f;
    constexpr float kStatePressed  = 0.12f;

    // ---- 字号 ----
    constexpr int kFsTitle = 14;
    constexpr int kFsBody  = 14;
    constexpr int kFsSmall = 11;

    constexpr const wchar_t* kFont    = L"Microsoft YaHei UI";
    constexpr const wchar_t* kFontNum = L"Segoe UI Variable";

    // 颜色插值 / 明暗微调。
    // 注意：函数名不能叫 Mix —— Windows 的 wingdi.h 里有同名宏。
    inline COLORREF Blend(COLORREF a, COLORREF b, float t) {
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        auto lerp = [t](int x, int y) { return (int)(x + (y - x) * t); };
        return RGB(lerp(GetRValue(a), GetRValue(b)),
                   lerp(GetGValue(a), GetGValue(b)),
                   lerp(GetBValue(a), GetBValue(b)));
    }

    inline COLORREF AccentInk(COLORREF accent) {
        if (accent == kPrimary) return kPrimary;
        return Blend(accent, kOnSurface, 0.45f);
    }

    inline int Clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

    inline COLORREF Lighten(COLORREF c, int d) {
        return RGB(Clamp255(GetRValue(c) + d), Clamp255(GetGValue(c) + d), Clamp255(GetBValue(c) + d));
    }

    inline COLORREF Darken(COLORREF c, int d) {
        return RGB(Clamp255(GetRValue(c) - d), Clamp255(GetGValue(c) - d), Clamp255(GetBValue(c) - d));
    }

} // namespace BoardTheme
