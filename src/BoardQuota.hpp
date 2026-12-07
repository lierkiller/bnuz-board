// BoardQuota.hpp - AI 额度重置倒计时的纯逻辑（不依赖 VinaUI，可单独测试）
//
// 周期模型：记一个「某次重置的时刻」anchor，加上周期自动向前/向后滚动，
// 下次重置 = 第一个严格大于 now 的 anchor + k·period（k 可为负）。
#pragma once

#include "BoardPch.hpp"
#include <cmath>
#include <cstdint>
#include <ctime>
#include <string>

namespace BoardQuota {

    struct Timer {
        std::wstring id;
        std::wstring name;
        int64_t anchor = 0;      // 某次重置时刻（Unix 秒）
        int periodDays = 7;
        bool enabled = true;
    };

    struct Palette {
        COLORREF green = RGB(0x1E, 0x8E, 0x3E);
        COLORREF amber = RGB(0xF9, 0xAB, 0x00);
        COLORREF red   = RGB(0xD9, 0x30, 0x25);
    };

    constexpr int64_t kHour = 3600;
    constexpr int64_t kDay  = 86400;
    constexpr int64_t kWeek = 7 * kDay;

    inline int64_t PeriodSec(const Timer& t) {
        const int d = t.periodDays < 1 ? 1 : (t.periodDays > 60 ? 60 : t.periodDays);
        return (int64_t)d * kDay;
    }

    inline int64_t NextReset(const Timer& t, int64_t now) {
        const int64_t p = PeriodSec(t);
        const int64_t diff = now - t.anchor;
        // 向下取整除法，保证 k 为负时也正确
        int64_t k = diff / p;
        if ((diff % p) != 0 && diff < 0) --k;
        int64_t next = t.anchor + (k + 1) * p;
        if (next <= now) next += p;   // 防御：理论上不会发生
        return next;
    }

    inline int64_t Remaining(const Timer& t, int64_t now) { return NextReset(t, now) - now; }

    inline int64_t AnchorFromNextReset(int64_t nextReset, int periodDays) {
        Timer t; t.periodDays = periodDays;
        return nextReset - PeriodSec(t);
    }

    inline COLORREF BlendColor(COLORREF a, COLORREF b, double t) {
        if (t < 0) t = 0; if (t > 1) t = 1;
        auto lerp = [t](int x, int y) { return (int)std::lround(x + (y - x) * t); };
        return RGB(lerp(GetRValue(a), GetRValue(b)), lerp(GetGValue(a), GetGValue(b)), lerp(GetBValue(a), GetBValue(b)));
    }

    // 按剩余时间的对数插值：7 天 绿 → 1 天 橙黄 → 1 小时 红
    inline COLORREF ColorFor(int64_t r, const Palette& p) {
        if (r >= kWeek) return p.green;
        if (r >= kDay)  return BlendColor(p.green, p.amber, std::log((double)kWeek / (double)r) / std::log(7.0));
        if (r >= kHour) return BlendColor(p.amber, p.red,   std::log((double)kDay / (double)r) / std::log(24.0));
        return p.red;
    }

    inline bool IsUrgent(int64_t r)   { return r < kHour; }
    inline bool IsUnderDay(int64_t r) { return r < kDay; }

    inline std::wstring FormatRemaining(int64_t sec) {
        if (sec < 0) sec = 0;
        wchar_t buf[48]{};
        if (sec >= kDay) {
            swprintf_s(buf, L"%lld天 %lld小时", (long long)(sec / kDay), (long long)((sec % kDay) / kHour));
        } else {
            swprintf_s(buf, L"%02lld:%02lld:%02lld", (long long)(sec / kHour), (long long)((sec % kHour) / 60), (long long)(sec % 60));
        }
        return buf;
    }

    inline std::wstring FormatResetAt(int64_t resetUnix, int64_t now) {
        std::tm r{}, n{};
        const time_t rt = (time_t)resetUnix, nt = (time_t)now;
        localtime_s(&r, &rt); localtime_s(&n, &nt);
        // 以本地日期差判断今天/明天
        std::tm rd = r, nd = n;
        rd.tm_hour = nd.tm_hour = 12; rd.tm_min = nd.tm_min = 0; rd.tm_sec = nd.tm_sec = 0;
        const int64_t days = (int64_t)std::llround(std::difftime(std::mktime(&rd), std::mktime(&nd)) / 86400.0);
        wchar_t hm[16]{}; swprintf_s(hm, L"%02d:%02d", r.tm_hour, r.tm_min);
        static const wchar_t* kWeekday[7] = { L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六" };
        if (days == 0) return std::wstring(L"今天 ") + hm;
        if (days == 1) return std::wstring(L"明天 ") + hm;
        if (days > 1 && days < 7) return std::wstring(kWeekday[r.tm_wday]) + L" " + hm;
        wchar_t buf[32]{}; swprintf_s(buf, L"%02d-%02d %s", r.tm_mon + 1, r.tm_mday, hm);
        return buf;
    }

} // namespace BoardQuota
