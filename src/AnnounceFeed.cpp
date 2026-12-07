#include "BoardPch.hpp"
// AnnounceFeed.cpp - 公告抓取实现
#include "AnnounceFeed.hpp"
#include "BoardHttp.hpp"

#include <Windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cwctype>

#pragma comment(lib, "winhttp.lib")

namespace AnnounceFeed {

    // ------------------------------------------------------------ 编码转换

    namespace {

        std::string WideToUtf8(const std::wstring& w) {
            if (w.empty()) return {};
            int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
            if (n <= 0) return {};
            std::string s(n, '\0');
            WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
            return s;
        }

        std::wstring Utf8ToWide(const std::string& s) {
            if (s.empty()) return {};
            int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
            if (n <= 0) return {};
            std::wstring w(n, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
            return w;
        }

        // 从 HTML 头部嗅探 charset，只认我们可能遇到的几种。
        // 教务部是 UTF-8；留 GBK 分支是为了以后加别的国内站点不用改代码。
        UINT SniffCodePage(const std::string& html) {
            std::string head = html.substr(0, (std::min)(html.size(), (size_t)4096));
            std::string lower;
            lower.reserve(head.size());
            for (char c : head) lower += (char)tolower((unsigned char)c);

            size_t p = lower.find("charset");
            if (p != std::string::npos) {
                size_t q = lower.find('=', p);
                if (q != std::string::npos) {
                    size_t s = q + 1;
                    while (s < lower.size() && (lower[s] == '"' || lower[s] == '\'' || lower[s] == ' ')) ++s;
                    size_t e = s;
                    while (e < lower.size() && (isalnum((unsigned char)lower[e]) || lower[e] == '-' || lower[e] == '_')) ++e;
                    std::string cs = lower.substr(s, e - s);
                    if (cs == "gb2312" || cs == "gbk" || cs == "gb18030") return 936;
                    if (cs == "utf-8" || cs == "utf8") return CP_UTF8;
                }
            }
            return CP_UTF8;
        }

        std::string DecodeToUtf8(const std::string& raw) {
            UINT cp = SniffCodePage(raw);
            if (cp == CP_UTF8) {
                // 已经是 UTF-8；顺手去掉 BOM
                if (raw.size() >= 3 &&
                    (unsigned char)raw[0] == 0xEF &&
                    (unsigned char)raw[1] == 0xBB &&
                    (unsigned char)raw[2] == 0xBF)
                    return raw.substr(3);
                return raw;
            }
            int n = MultiByteToWideChar(cp, 0, raw.c_str(), (int)raw.size(), nullptr, 0);
            if (n <= 0) return raw;
            std::wstring w(n, L'\0');
            MultiByteToWideChar(cp, 0, raw.c_str(), (int)raw.size(), w.data(), n);
            return WideToUtf8(w);
        }

        // ------------------------------------------------ 极简 HTML 扫描

        std::string ToLowerAscii(std::string s) {
            for (char& c : s) c = (char)tolower((unsigned char)c);
            return s;
        }

        // 在 html 中从 from 开始找下一个 <li ...>，返回标签结束位置 '>' 的下标；没有返回 npos
        size_t FindNextLi(const std::string& html, size_t from, std::string& attrs) {
            size_t p = from;
            while (true) {
                p = html.find("<li", p);
                if (p == std::string::npos) return std::string::npos;
                // 必须是标签边界，避免匹配 <link
                size_t after = p + 3;
                if (after < html.size()) {
                    char c = html[after];
                    if (!(c == '>' || c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '/')) {
                        p = after;
                        continue;
                    }
                }
                size_t gt = html.find('>', after);
                if (gt == std::string::npos) return std::string::npos;
                attrs = html.substr(p, gt - p + 1);
                return gt;
            }
        }

        // 取属性值（大小写不敏感），支持双引号/单引号/无引号
        std::string GetAttr(const std::string& tag, const std::string& name) {
            std::string lowerTag = ToLowerAscii(tag);
            std::string lowerName = ToLowerAscii(name);
            size_t p = 0;
            while (true) {
                p = lowerTag.find(lowerName, p);
                if (p == std::string::npos) return {};
                // 属性名前必须是空白
                if (p > 0) {
                    char prev = lowerTag[p - 1];
                    if (!(prev == ' ' || prev == '\t' || prev == '\r' || prev == '\n')) { p += lowerName.size(); continue; }
                }
                size_t q = p + lowerName.size();
                while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) ++q;
                if (q >= tag.size() || tag[q] != '=') { p = q; continue; }
                ++q;
                while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) ++q;
                if (q >= tag.size()) return {};
                char quote = tag[q];
                if (quote == '"' || quote == '\'') {
                    size_t e = tag.find(quote, q + 1);
                    if (e == std::string::npos) return {};
                    return tag.substr(q + 1, e - q - 1);
                }
                size_t e = q;
                while (e < tag.size() && tag[e] != ' ' && tag[e] != '\t' && tag[e] != '\r' && tag[e] != '\n' && tag[e] != '>')
                    ++e;
                return tag.substr(q, e - q);
            }
        }

        // 去掉标签、解实体、折叠空白
        std::wstring TextOf(const std::string& utf8Fragment) {
            return BoardModel::NormalizeText(Utf8ToWide(utf8Fragment));
        }

        std::wstring StripTags(const std::string& s) {
            std::string out;
            out.reserve(s.size());
            bool inTag = false;
            for (char c : s) {
                if (c == '<') { inTag = true; continue; }
                if (c == '>') { inTag = false; continue; }
                if (!inTag) out += c;
            }
            return TextOf(out);
        }

        // 在片段里找 YYYY-MM-DD
        bool ExtractDate(const std::string& s, std::wstring& out) {
            for (size_t i = 0; i + 10 <= s.size(); ++i) {
                if (!isdigit((unsigned char)s[i])) continue;
                bool ok = isdigit((unsigned char)s[i + 1]) && isdigit((unsigned char)s[i + 2]) &&
                          isdigit((unsigned char)s[i + 3]) && s[i + 4] == '-' &&
                          isdigit((unsigned char)s[i + 5]) && isdigit((unsigned char)s[i + 6]) && s[i + 7] == '-' &&
                          isdigit((unsigned char)s[i + 8]) && isdigit((unsigned char)s[i + 9]);
                if (!ok) continue;
                wchar_t buf[16];
                for (int k = 0; k < 10; ++k) buf[k] = (wchar_t)s[i + k];
                buf[10] = 0;
                out = buf;
                return true;
            }
            return false;
        }

    } // namespace

    // ------------------------------------------------------------ 解析

    std::vector<BoardModel::AnnounceItem>
    ParseListHtml(const std::string& utf8Html,
                  const std::wstring& pageUrl,
                  const std::wstring& source,
                  int limit) {
        std::vector<BoardModel::AnnounceItem> items;
        if (utf8Html.empty()) return items;

        // ---- 主规则：<li class="line"> ... <a href="...">标题</a> ... <span>日期</span> ... </li> ----
        size_t pos = 0;
        while ((int)items.size() < limit) {
            std::string attrs;
            size_t gt = FindNextLi(utf8Html, pos, attrs);
            if (gt == std::string::npos) break;

            std::string cls = GetAttr(attrs, "class");
            std::string lowerCls = ToLowerAscii(cls);
            if (lowerCls.find("line") == std::string::npos) {
                pos = gt + 1;
                continue;
            }

            size_t liEnd = utf8Html.find("</li>", gt);
            if (liEnd == std::string::npos) liEnd = (std::min)(utf8Html.size(), gt + 2000);
            std::string block = utf8Html.substr(gt + 1, liEnd - gt - 1);
            pos = liEnd + 5;

            BoardModel::AnnounceItem it;
            it.source = source;

            // 日期
            if (!ExtractDate(block, it.date)) continue;

            // <a href title>...</a>
            size_t aStart = block.find("<a");
            if (aStart == std::string::npos) continue;
            size_t aGt = block.find('>', aStart);
            if (aGt == std::string::npos) continue;
            std::string aTag = block.substr(aStart, aGt - aStart + 1);
            std::string href = GetAttr(aTag, "href");
            if (href.empty()) continue;
            size_t aEnd = block.find("</a>", aGt);
            std::string inner = (aEnd == std::string::npos)
                ? block.substr(aGt + 1)
                : block.substr(aGt + 1, aEnd - aGt - 1);

            std::wstring text = StripTags(inner);
            if (text.empty()) {
                // 退化：用 title 属性
                text = TextOf(GetAttr(aTag, "title"));
            }
            if (text.empty()) continue;

            // 标题属性优先（通常是纯标题，没有【分类】前缀）—— 这里保留 span 文本，
            // 因为它带【分类】，后面 SplitCategory 会拆开，信息更全。
            it.title = text;
            it.link  = BoardModel::ResolveUrl(pageUrl, Utf8ToWide(href));
            it.id    = BoardModel::StableIdFromLink(it.link);
            if (it.id.empty()) continue;

            items.push_back(std::move(it));
        }

        // ---- 备用规则：任何 <a href="*.htm"> 后面 400 字符内出现日期 ----
        // 只在主规则完全没解析出东西时启用。实测这条容易把导航菜单里的链接
        // （带 ?query / #fragment 的、跨站的）也收进来，所以下面加了过滤。
        if (items.empty()) {
            // 取页面自身 host，用来拒绝跨站链接
            //（教务部页面侧栏挂着 one.bnuzh.edu.cn 的入口，会被这条规则误收）
            std::wstring pageHost;
            {
                size_t p = pageUrl.find(L"://");
                if (p != std::wstring::npos) {
                    size_t s = p + 3;
                    size_t e = pageUrl.find(L'/', s);
                    pageHost = pageUrl.substr(s, (e == std::wstring::npos) ? std::wstring::npos : e - s);
                }
            }

            size_t p = 0;
            while ((int)items.size() < limit) {
                p = utf8Html.find("<a", p);
                if (p == std::string::npos) break;
                size_t g = utf8Html.find('>', p);
                if (g == std::string::npos) break;
                std::string tag = utf8Html.substr(p, g - p + 1);
                std::string href = GetAttr(tag, "href");
                p = g + 1;
                if (href.empty()) continue;

                // 过滤 1：带查询串或锚点的不可能是列表项正文
                if (href.find('?') != std::string::npos) continue;
                if (href.find('#') != std::string::npos) continue;

                std::string lowerHref = ToLowerAscii(href);
                if (lowerHref.find(".htm") == std::string::npos) continue;
                if (lowerHref.find("index") != std::string::npos) continue;

                // 过滤 2：跨站链接一律不要
                {
                    const std::wstring abs = BoardModel::ResolveUrl(pageUrl, Utf8ToWide(href));
                    if (!pageHost.empty()) {
                        size_t ap = abs.find(L"://");
                        if (ap != std::wstring::npos) {
                            size_t as = ap + 3;
                            size_t ae = abs.find(L'/', as);
                            const std::wstring host =
                                abs.substr(as, (ae == std::wstring::npos) ? std::wstring::npos : ae - as);
                            if (_wcsicmp(host.c_str(), pageHost.c_str()) != 0) continue;
                        }
                    }
                }

                size_t e = utf8Html.find("</a>", g);
                if (e == std::string::npos) continue;
                std::wstring text = StripTags(utf8Html.substr(g + 1, e - g - 1));
                if (text.empty() || text.size() < 6) continue;

                size_t win = (std::min)(utf8Html.size(), e + 400);
                std::wstring date;
                if (!ExtractDate(utf8Html.substr(e, win - e), date)) continue;

                BoardModel::AnnounceItem it;
                it.title  = text;
                it.link   = BoardModel::ResolveUrl(pageUrl, Utf8ToWide(href));
                it.id     = BoardModel::StableIdFromLink(it.link);
                it.date   = date;
                it.source = source;
                if (it.id.empty()) continue;

                bool dup = false;
                for (auto& x : items) if (x.id == it.id) { dup = true; break; }
                if (dup) continue;
                items.push_back(std::move(it));
            }
        }

        return items;
    }

    // ------------------------------------------------------------ 传输

    namespace {

        std::wstring ExplainWin32Error(DWORD err) {
            switch (err) {
            case ERROR_WINHTTP_TIMEOUT:            return L"连接超时";
            case ERROR_WINHTTP_CANNOT_CONNECT:     return L"连不上服务器";
            case ERROR_WINHTTP_NAME_NOT_RESOLVED:  return L"域名解析失败";
            case ERROR_WINHTTP_SECURE_FAILURE:     return L"TLS 证书校验失败";
            case ERROR_WINHTTP_CONNECTION_ERROR:   return L"连接被中断";
            case ERROR_WINHTTP_INVALID_URL:        return L"网址格式不对";
            case ERROR_WINHTTP_UNRECOGNIZED_SCHEME:return L"不支持的协议";
            default: {
                wchar_t buf[128];
                swprintf_s(buf, L"网络错误 (WinHTTP %u)", err);
                return buf;
            }
            }
        }

        // 成功返回 true，raw 收到响应体
        bool HttpGet(const std::wstring& url,int timeoutMs,std::string& raw,int& statusOut,std::wstring& errOut,
                     const std::shared_ptr<Cancellation>& cancellation) {
            return BoardHttp::Get(url,timeoutMs,raw,statusOut,errOut,cancellation);
        }
    } // namespace

    FetchResult FetchPage(const std::wstring& url,
                          const std::wstring& source,
                          int limit,
                          int timeoutMs, std::shared_ptr<Cancellation> cancellation) {
        FetchResult r;
        std::string raw;
        std::wstring err;
        int status = 0;
        if (!HttpGet(url, timeoutMs, raw, status, err, cancellation)) {
            r.ok = false;
            r.error = err.empty() ? L"抓取失败" : err;
            r.httpStatus = status;
            return r;
        }
        std::string utf8 = DecodeToUtf8(raw);
        r.items = ParseListHtml(utf8, url, source, limit);
        r.httpStatus = status;
        if (r.items.empty()) {
            r.ok = false;
            r.error = L"页面能打开，但没解析出公告（可能改版了）";
            return r;
        }
        r.ok = true;
        return r;
    }

} // namespace AnnounceFeed
