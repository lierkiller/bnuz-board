#include "BoardPch.hpp"
// BoardModel.cpp - 数据模型的工具函数实现
#include "BoardModel.hpp"

#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cwctype>
#include <random>
#include <cstdio>

namespace BoardModel {

    int64_t NowUnix() {
        return static_cast<int64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
    }

    std::wstring FormatTime(int64_t unixSec) {
        if (unixSec <= 0) return L"--";
        __time64_t t = static_cast<__time64_t>(unixSec);
        tm local{};
        if (_localtime64_s(&local, &t) != 0) return L"--";
        wchar_t buf[32];
        swprintf_s(buf, L"%04d-%02d-%02d %02d:%02d",
            local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
            local.tm_hour, local.tm_min);
        return buf;
    }

    std::wstring FormatRelative(int64_t unixSec, int64_t nowSec) {
        if (unixSec <= 0) return L"";
        int64_t d = nowSec - unixSec;
        if (d < 0) d = 0;
        if (d < 60)            return L"刚刚";
        if (d < 3600)          return std::to_wstring(d / 60) + L" 分钟前";
        if (d < 86400)         return std::to_wstring(d / 3600) + L" 小时前";
        if (d < 86400LL * 30)  return std::to_wstring(d / 86400) + L" 天前";
        if (d < 86400LL * 365) return std::to_wstring(d / (86400LL * 30)) + L" 个月前";
        return std::to_wstring(d / (86400LL * 365)) + L" 年前";
    }

    int64_t ParseDateToUnix(const std::wstring& s) {
        int y = 0, m = 0, d = 0;
        if (swscanf_s(s.c_str(), L"%d-%d-%d", &y, &m, &d) != 3) return 0;
        if (y < 1970 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
        tm local{};
        local.tm_year = y - 1900;
        local.tm_mon  = m - 1;
        local.tm_mday = d;
        local.tm_hour = 0;
        local.tm_min  = 0;
        local.tm_sec  = 0;
        local.tm_isdst = -1;
        __time64_t t = _mktime64(&local);
        if (t < 0) return 0;
        return static_cast<int64_t>(t);
    }

    std::wstring StableIdFromLink(const std::wstring& link) {
        // 教务部详情页形如 .../tzgg/9ddaa4e1215941f7977295cd02c6e892.htm
        // 取最后一段去掉扩展名；这是最稳的稳定键。
        size_t slash = link.find_last_of(L"/\\");
        std::wstring last = (slash == std::wstring::npos) ? link : link.substr(slash + 1);
        size_t dot = last.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) last = last.substr(0, dot);
        if (!last.empty()) return last;

        // 退化：FNV-1a
        uint64_t h = 1469598103934665603ULL;
        for (wchar_t c : link) {
            h ^= static_cast<uint64_t>(c);
            h *= 1099511628211ULL;
        }
        wchar_t buf[24];
        swprintf_s(buf, L"%016llx", static_cast<unsigned long long>(h));
        return buf;
    }

    std::wstring ResolveUrl(const std::wstring& base, const std::wstring& href) {
        if (href.empty()) return base;
        // 已经是绝对地址
        if (href.find(L"://") != std::wstring::npos) return href;
        // 协议相对 //host/path
        if (href.size() >= 2 && href[0] == L'/' && href[1] == L'/') {
            size_t p = base.find(L"://");
            if (p == std::wstring::npos) return href;
            return base.substr(0, p + 1) + href;
        }

        // 拆出 协议://主机
        size_t schemeEnd = base.find(L"://");
        if (schemeEnd == std::wstring::npos) return href;
        size_t hostStart = schemeEnd + 3;
        size_t pathStart = base.find(L'/', hostStart);
        std::wstring origin = (pathStart == std::wstring::npos) ? base : base.substr(0, pathStart);
        std::wstring basePath = (pathStart == std::wstring::npos) ? L"/" : base.substr(pathStart);

        if (href[0] == L'/') {
            // 站内绝对路径
            size_t q = basePath.find(L'?');
            if (q != std::wstring::npos) basePath = basePath.substr(0, q);
            // 去掉重复斜杠
            std::wstring h = href;
            while (h.size() > 1 && h[1] == L'/') h.erase(1, 1);
            return origin + h;
        }

        // 相对路径：以 basePath 所在目录为基准
        size_t lastSlash = basePath.find_last_of(L'/');
        std::wstring dir = (lastSlash == std::wstring::npos) ? L"/" : basePath.substr(0, lastSlash + 1);

        std::wstring combined = dir + href;
        // 处理 ./ 和 ../
        std::vector<std::wstring> parts;
        size_t i = 0;
        bool absolute = (!combined.empty() && combined[0] == L'/');
        while (i < combined.size()) {
            size_t j = combined.find(L'/', i);
            if (j == std::wstring::npos) j = combined.size();
            std::wstring seg = combined.substr(i, j - i);
            if (seg == L"." || seg.empty()) {
                // 跳过
            } else if (seg == L"..") {
                if (!parts.empty()) parts.pop_back();
            } else {
                parts.push_back(seg);
            }
            i = j + 1;
        }
        std::wstring out = absolute ? L"/" : L"";
        for (size_t k = 0; k < parts.size(); ++k) {
            if (k) out += L'/';
            out += parts[k];
        }
        return origin + out;
    }

    void SplitCategory(const std::wstring& raw, std::wstring& category, std::wstring& title) {
        category.clear();
        title = raw;
        // 前导空白
        size_t b = title.find_first_not_of(L" \t\r\n");
        if (b == std::wstring::npos) { title.clear(); return; }
        if (b) title.erase(0, b);
        if (title.size() >= 2 && title[0] == 0x3010 /*【*/) {
            size_t e = title.find(0x3011 /*】*/);
            if (e != std::wstring::npos && e > 1) {
                category = title.substr(1, e - 1);
                title = title.substr(e + 1);
                size_t b2 = title.find_first_not_of(L" \t\r\n");
                if (b2 == std::wstring::npos) title.clear();
                else if (b2) title.erase(0, b2);
            }
        }
    }

    std::wstring NormalizeText(const std::wstring& in) {
        std::wstring out;
        out.reserve(in.size());
        bool prevSpace = false;
        for (size_t i = 0; i < in.size(); ++i) {
            wchar_t c = in[i];
            if (c == L'&') {
                // 常见实体
                struct { const wchar_t* name; wchar_t ch; } table[] = {
                    { L"&amp;",  L'&' }, { L"&lt;",  L'<' }, { L"&gt;",  L'>' },
                    { L"&quot;", L'"' }, { L"&#39;", L'\'' }, { L"&apos;", L'\'' },
                    { L"&nbsp;", L' ' }, { L"&mdash;", 0x2014 }, { L"&ndash;", 0x2013 },
                    { L"&hellip;", 0x2026 }, { L"&ldquo;", 0x201C }, { L"&rdquo;", 0x201D },
                    { L"&middot;", 0xB7 }, { L"&times;", 0xD7 },
                };
                bool matched = false;
                for (auto& e : table) {
                    size_t len = wcslen(e.name);
                    if (in.compare(i, len, e.name) == 0) {
                        out += e.ch;
                        i += len - 1;
                        matched = true;
                        break;
                    }
                }
                if (matched) { prevSpace = false; continue; }
                // 数字实体 &#123; / &#x1F600;
                if (i + 2 < in.size() && in[i + 1] == L'#') {
                    size_t semi = in.find(L';', i + 2);
                    if (semi != std::wstring::npos && semi - i <= 10) {
                        std::wstring num = in.substr(i + 2, semi - i - 2);
                        long code = 0;
                        if (!num.empty() && (num[0] == L'x' || num[0] == L'X'))
                            code = wcstol(num.c_str() + 1, nullptr, 16);
                        else
                            code = wcstol(num.c_str(), nullptr, 10);
                        if (code > 0 && code <= 0x10FFFF) {
                            out += static_cast<wchar_t>(code);
                            i = semi;
                            prevSpace = false;
                            continue;
                        }
                    }
                }
            }
            // 折叠空白
            if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0x00A0) {
                if (!prevSpace && !out.empty()) out += L' ';
                prevSpace = true;
                continue;
            }
            prevSpace = false;
            out += c;
        }
        while (!out.empty() && out.back() == L' ') out.pop_back();
        return out;
    }

    std::wstring Ellipsize(const std::wstring& in, size_t maxChars) {
        if (in.size() <= maxChars) return in;
        if (maxChars <= 1) return L"\x2026";
        return in.substr(0, maxChars - 1) + L"\x2026";
    }

    unsigned long ParseHexColor(const std::wstring& hex, unsigned long def) {
        std::wstring s = hex;
        size_t b = s.find_first_not_of(L" \t");
        if (b == std::wstring::npos) return def;
        s = s.substr(b);
        if (!s.empty() && s[0] == L'#') s.erase(0, 1);
        if (s.size() != 6) return def;
        for (wchar_t c : s) {
            if (!iswxdigit(c)) return def;
        }
        unsigned long v = wcstoul(s.c_str(), nullptr, 16);
        // ".vina" / CSS 写法是 #RRGGBB
        return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
    }

    std::wstring ToHexColor(unsigned long color) {
        wchar_t buf[16];
        swprintf_s(buf, L"#%02X%02X%02X",
            GetRValue(color), GetGValue(color), GetBValue(color));
        return buf;
    }

    std::wstring NewId(const wchar_t* prefix) {
        static std::mt19937_64 gen(std::random_device{}());
        uint64_t v = gen();
        wchar_t buf[40];
        swprintf_s(buf, L"%s%012llx", prefix,
            static_cast<unsigned long long>(v & 0xFFFFFFFFFFFFULL));
        return buf;
    }

    BoardQuota::Palette BoardSettings::QuotaPalette() const {
        BoardQuota::Palette p;
        p.green = static_cast<COLORREF>(ParseHexColor(quotaGreen, p.green));
        p.amber = static_cast<COLORREF>(ParseHexColor(quotaAmber, p.amber));
        p.red   = static_cast<COLORREF>(ParseHexColor(quotaRed,   p.red));
        return p;
    }

    BoardSettings BoardSettings::Defaults() {
        BoardSettings s;
        // 已实测：HTTP 200 / UTF-8 / 33 KB / 20 条一页 / 共 1070 篇 / 尾页 index53.htm
        // 注意这是校内地址（172.31.8.215），出校网会连不上，程序会自动降级。
        s.sources.push_back({ L"教务部", L"https://jwb.bnuzh.edu.cn/tzgg/index.htm", true });
        const int64_t now = NowUnix();
        s.quotas.push_back({ NewId(L"q"), L"GPT",    now, 7, true });
        s.quotas.push_back({ NewId(L"q"), L"Gemini", now, 7, true });
        return s;
    }

} // namespace BoardModel
