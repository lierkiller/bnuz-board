#include "BoardPch.hpp"
// BoardStore.cpp - 持久化层实现
//
// 复用 PoggetCore 的 VinaStorage（本体同款 .vina 读写引擎），白拿：
//   * 原子写入（临时文件 + 原子替换）
//   * 自动备份 + 主文件损坏时自动回滚
//   * 进程级文件锁（两个实例同时跑时，后来者读到的是安全副本）
//
// 我们只负责"字段 <-> 结构体"的映射。
//
// ⚠️ 两个必须记住的 VinaStorage 特性（都踩过）：
//   1) Proxy::operator= 只认 int / double / bool / std::wstring / float。
//      传 long long 会静默丢弃（只打一句 warning 就 return），所以时间戳统一转 int。
//   2) 读值要用 GetMapPtr() 做只读查找，不要走 st[root][L"不存在的键"]——
//      那会在文件里凭空创建一个空对象。
#include "BoardStore.hpp"
#include "BoardSchedule.hpp"

#include <ShlObj.h>

#include <algorithm>
#include <unordered_set>

// ---------------------------------------------------------------- 小工具

namespace {

    std::wstring GetRoamingAppData() {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p)) && p) {
            std::wstring s(p);
            CoTaskMemFree(p);
            return s;
        }
        if (p) CoTaskMemFree(p);
        wchar_t buf[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH)) return buf;
        return L".";
    }

    bool EnsureDir(const std::wstring& d) {
        if (d.empty()) return false;
        DWORD attr = GetFileAttributesW(d.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) return true;
        std::wstring cur;
        for (size_t i = 0; i < d.size(); ++i) {
            cur += d[i];
            if (d[i] == L'\\' || d[i] == L'/') {
                if (cur.size() > 3) CreateDirectoryW(cur.c_str(), nullptr);
            }
        }
        CreateDirectoryW(d.c_str(), nullptr);
        attr = GetFileAttributesW(d.c_str());
        return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
    }

    // ---- variant 取值：手写分支，不用模板 ----
    // 之前用 template<typename T> + std::get_if<T>，本机 MSVC 对 std::wstring 会报 C2672。

    bool VariantToWString(const VinaStorageValue& v, std::wstring& out) {
        if (const auto* p = std::get_if<std::wstring>(&v)) { out = *p; return true; }
        if (const auto* p = std::get_if<int>(&v))    { out = std::to_wstring(*p); return true; }
        if (const auto* p = std::get_if<double>(&v)) { out = std::to_wstring(*p); return true; }
        if (const auto* p = std::get_if<bool>(&v))   { out = *p ? L"true" : L"false"; return true; }
        return false;
    }

    bool VariantToBool(const VinaStorageValue& v, bool& out) {
        if (const auto* p = std::get_if<bool>(&v)) { out = *p; return true; }
        if (const auto* p = std::get_if<int>(&v))  { out = (*p) != 0; return true; }
        return false;
    }

    bool VariantToI64(const VinaStorageValue& v, long long& out) {
        if (const auto* p = std::get_if<int>(&v))    { out = *p; return true; }
        if (const auto* p = std::get_if<double>(&v)) { out = (long long)(*p); return true; }
        if (const auto* p = std::get_if<bool>(&v))   { out = *p ? 1 : 0; return true; }
        return false;
    }

    // 在给定 map 上做只读查找
    const VinaStorageValue* FindIn(const VinaStorageObjectMap* m, const std::wstring& key) {
        if (!m) return nullptr;
        auto it = m->find(key);
        return it == m->end() ? nullptr : &it->second;
    }

    // root 下的嵌套对象；不存在返回 nullptr，且**不会创建**
    std::shared_ptr<VinaStorageNestedObject>
    PeekNested(VinaStorage& st, const std::wstring& root, const std::wstring& key) {
        const VinaStorageValue* v = FindIn(st[root].GetMapPtr(), key);
        if (!v) return nullptr;
        if (const auto* p = std::get_if<std::shared_ptr<VinaStorageNestedObject>>(v)) return *p;
        return nullptr;
    }

    // 板子的两个固定根对象名
    const std::wstring kRootSettings = L"PoggetBoardRef";
    const std::wstring kRootData     = L"PoggetBoardDataRef";

    // 根对象下的标量
    std::wstring RootText(VinaStorage& st, const std::wstring& key, const std::wstring& def) {
        const VinaStorageValue* v = FindIn(st[kRootSettings].GetMapPtr(), key);
        std::wstring out;
        return (v && VariantToWString(*v, out)) ? out : def;
    }
    bool RootFlag(VinaStorage& st, const std::wstring& key, bool def) {
        const VinaStorageValue* v = FindIn(st[kRootSettings].GetMapPtr(), key);
        bool out = false;
        return (v && VariantToBool(*v, out)) ? out : def;
    }
    int RootNumber(VinaStorage& st, const std::wstring& key, int def) {
        const VinaStorageValue* v = FindIn(st[kRootSettings].GetMapPtr(), key);
        long long out = 0;
        return (v && VariantToI64(*v, out)) ? (int)out : def;
    }

    // 数据根对象下的标量
    std::wstring DataText(VinaStorage& st, const std::wstring& key, const std::wstring& def) {
        const VinaStorageValue* v = FindIn(st[kRootData].GetMapPtr(), key);
        std::wstring out;
        return (v && VariantToWString(*v, out)) ? out : def;
    }
    bool DataFlag(VinaStorage& st, const std::wstring& key, bool def) {
        const VinaStorageValue* v = FindIn(st[kRootData].GetMapPtr(), key);
        bool out = false;
        return (v && VariantToBool(*v, out)) ? out : def;
    }
    long long DataNumber(VinaStorage& st, const std::wstring& key, long long def) {
        const VinaStorageValue* v = FindIn(st[kRootData].GetMapPtr(), key);
        long long out = 0;
        return (v && VariantToI64(*v, out)) ? out : def;
    }

    // 数据根对象 -> 子对象 -> 键
    const VinaStorageValue* SubKey(VinaStorage& st, const std::wstring& sub, const std::wstring& key) {
        auto n = PeekNested(st, kRootData, sub);
        if (!n) return nullptr;
        return FindIn(&n->data, key);
    }
    std::wstring SubText(VinaStorage& st, const std::wstring& sub,
                         const std::wstring& key, const std::wstring& def) {
        const VinaStorageValue* v = SubKey(st, sub, key);
        std::wstring out;
        return (v && VariantToWString(*v, out)) ? out : def;
    }
    bool SubFlag(VinaStorage& st, const std::wstring& sub,
                 const std::wstring& key, bool def) {
        const VinaStorageValue* v = SubKey(st, sub, key);
        bool out = false;
        return (v && VariantToBool(*v, out)) ? out : def;
    }
    long long SubNumber(VinaStorage& st, const std::wstring& sub,
                        const std::wstring& key, long long def) {
        const VinaStorageValue* v = SubKey(st, sub, key);
        long long out = 0;
        return (v && VariantToI64(*v, out)) ? out : def;
    }

    // 设置根对象 -> 子对象 -> 键（公告源用）
    std::wstring SettingSubText(VinaStorage& st, const std::wstring& sub,
                                const std::wstring& key, const std::wstring& def) {
        auto n = PeekNested(st, kRootSettings, sub);
        if (!n) return def;
        const VinaStorageValue* v = FindIn(&n->data, key);
        std::wstring out;
        return (v && VariantToWString(*v, out)) ? out : def;
    }
    bool SettingSubFlag(VinaStorage& st, const std::wstring& sub,
                        const std::wstring& key, bool def) {
        auto n = PeekNested(st, kRootSettings, sub);
        if (!n) return def;
        const VinaStorageValue* v = FindIn(&n->data, key);
        bool out = false;
        return (v && VariantToBool(*v, out)) ? out : def;
    }
    long long SettingSubNumber(VinaStorage& st, const std::wstring& sub,
                               const std::wstring& key, long long def) {
        auto n = PeekNested(st, kRootSettings, sub);
        if (!n) return def;
        const VinaStorageValue* v = FindIn(&n->data, key);
        long long out = 0;
        return (v && VariantToI64(*v, out)) ? out : def;
    }

    // 列出根对象下所有匹配前缀的嵌套对象键名
    std::vector<std::wstring> ListUnder(VinaStorage& st, const std::wstring& root,
                                        const std::wstring& prefix) {
        std::vector<std::wstring> out;
        const VinaStorageObjectMap* m = st[root].GetMapPtr();
        if (!m) return out;
        for (const auto& kv : *m) {
            if (kv.first.rfind(prefix, 0) != 0) continue;
            if (std::holds_alternative<std::shared_ptr<VinaStorageNestedObject>>(kv.second))
                out.push_back(kv.first);
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    std::vector<BoardQuota::Timer> LoadQuotasFrom(VinaStorage& st) {
        std::vector<BoardQuota::Timer> out;
        for (const auto& key : ListUnder(st, kRootSettings, L"Quota_")) {
            BoardQuota::Timer q;
            q.id = SettingSubText(st, key, L"id", L"");
            if (q.id.empty()) q.id = BoardModel::NewId(L"q");
            q.name = SettingSubText(st, key, L"name", L"未命名");
            const std::wstring anchorStr = SettingSubText(st, key, L"anchor", L"");
            if (!anchorStr.empty()) q.anchor = std::wcstoll(anchorStr.c_str(), nullptr, 10);
            else q.anchor = SettingSubNumber(st, key, L"anchor", BoardModel::NowUnix());
            const int pd = static_cast<int>(SettingSubNumber(st, key, L"periodDays", 7));
            q.periodDays = std::clamp(pd, 1, 60);
            q.enabled = SettingSubFlag(st, key, L"enabled", true);
            out.push_back(std::move(q));
            if (out.size() >= 12) break;
        }
        return out;
    }

    // 把数据根下某个子对象整体清空（保留子对象本身的键）
    void ClearSub(VinaStorage& st, const std::wstring& sub) {
        auto n = PeekNested(st, kRootData, sub);
        if (!n) return;
        std::vector<std::wstring> keys;
        keys.reserve(n->data.size());
        for (const auto& kv : n->data) keys.push_back(kv.first);
        for (auto& k : keys) st[kRootData][sub][k].remove();
    }

    // 时间戳：unix 秒转 int（VinaStorage 的 Proxy 不接受 long long）
    int AsInt(int64_t v) { return static_cast<int>(v); }

} // namespace

// ---------------------------------------------------------------- Impl

struct BoardStore::Impl {
    VinaStorage settings;
    VinaStorage data;
};

// ---------------------------------------------------------------- 生命周期

BoardStore::BoardStore() : impl_(new Impl()) {}

BoardStore::~BoardStore() {
    delete impl_;
    impl_ = nullptr;
}

std::wstring BoardStore::SettingsPath() const { return dir_ + L"\\Board.vina"; }
std::wstring BoardStore::DataPath()     const { return dir_ + L"\\Data.vina"; }
std::wstring BoardStore::TriggerPath()  const { return dir_ + L"\\refresh.trigger"; }

bool BoardStore::Load() {
    wchar_t overrideDir[32768]{};
    const DWORD overrideSize=GetEnvironmentVariableW(L"POGGET_BOARD_DATA_DIR",overrideDir,32768);
    dir_ = overrideSize>0 && overrideSize<32768 ? overrideDir : GetRoamingAppData() + L"\\Vilinko\\PoggetBoard";
    ++revision_;
    if (!EnsureDir(dir_)) {
        lastError_ = L"无法创建数据目录：" + dir_;
        return false;
    }

    settings_ = BoardModel::BoardSettings::Defaults();
    data_     = BoardModel::BoardData{};
    knownSeenIds_.clear();
    lastError_.clear();

    const std::wstring sRoot = L"PoggetBoardRef";
    const std::wstring dRoot = L"PoggetBoardDataRef";

    // ================================================================ 设置
    const bool settingsExisted =
        (GetFileAttributesW(SettingsPath().c_str()) != INVALID_FILE_ATTRIBUTES);
    bool migratedSettings = false;

    auto sres = impl_->settings.TryLoad(SettingsPath());
    if (sres.ok()) {
        auto& S = impl_->settings;

        settings_.refreshSec = RootNumber(S, L"refreshSec", settings_.refreshSec);
        settings_.windowW    = RootNumber(S, L"windowW",    settings_.windowW);
        settings_.windowH    = RootNumber(S, L"windowH",    settings_.windowH);
        settings_.windowX    = RootNumber(S, L"windowX",    settings_.windowX);
        settings_.windowY    = RootNumber(S, L"windowY",    settings_.windowY);
        settings_.lastTab    = RootNumber(S, L"lastTab",    settings_.lastTab);
        settings_.showRead   = RootFlag(S, L"showRead",   settings_.showRead);
        // 窗口层次。老版本配置里只有 topMost 没有 desktopLayer ——
        // 那种情况**直接采用新默认值（桌面层）**，因为老配置的 topMost=true
        // 只是当时"永远置顶"的默认行为，不代表用户的选择。
        {
            const bool hasNewKey = (FindIn(S[kRootSettings].GetMapPtr(), L"desktopLayer") != nullptr);
            settings_.desktopLayer = hasNewKey ? RootFlag(S, L"desktopLayer", settings_.desktopLayer)
                                               : true;   // 老配置 -> 升级到桌面层
        }
        settings_.autoStart  = RootFlag(S, L"autoStart",  settings_.autoStart);
        settings_.opacity    = RootNumber(S, L"opacity",  settings_.opacity);
        settings_.accent     = RootText(S, L"accent",     settings_.accent);
        settings_.edgeHide = RootFlag(S,L"edgeHide",true);
        settings_.todoView = std::clamp(RootNumber(S,L"todoView",0),0,2);
        settings_.showCompleted = RootFlag(S,L"showCompleted",false);
        settings_.styleVersion = RootNumber(S, L"styleVersion", 1);
        settings_.quotaGreen = RootText(S, L"quotaGreen", settings_.quotaGreen);
        settings_.quotaAmber = RootText(S, L"quotaAmber", settings_.quotaAmber);
        settings_.quotaRed   = RootText(S, L"quotaRed",   settings_.quotaRed);

        auto loadedQuotas = LoadQuotasFrom(S);
        if (settings_.styleVersion >= 2) {
            settings_.quotas = std::move(loadedQuotas);
        } else {
            if (!loadedQuotas.empty()) settings_.quotas = std::move(loadedQuotas);
            if (_wcsicmp(settings_.accent.c_str(), L"#EB9B91") == 0) settings_.accent = L"#0B57D0";
            if (settings_.windowH < 620) settings_.windowH = 620;
            settings_.styleVersion = 2;
            migratedSettings = true;
        }

        // 公告源：Source_0{ name, url, enabled }, Source_1{ ... }
        std::vector<BoardModel::AnnounceSource> loaded;
        for (const auto& key : ListUnder(S, kRootSettings, L"Source_")) {
            const std::wstring nm  = SettingSubText(S, key, L"name", L"");
            const std::wstring url = SettingSubText(S, key, L"url",  L"");
            if (nm.empty() || url.empty()) continue;
            BoardModel::AnnounceSource src;
            src.name    = nm;
            src.url     = url;
            src.enabled = SettingSubFlag(S, key, L"enabled", true);
            loaded.push_back(std::move(src));
        }
        if (!loaded.empty()) settings_.sources = std::move(loaded);

        // 兜底：防止手改配置把程序改成 1 秒刷一次学校服务器
        if (settings_.refreshSec < 300) settings_.refreshSec = 300;
        if (settings_.windowW < 280)    settings_.windowW = 280;
        if (settings_.windowH < 260)    settings_.windowH = 260;
        if (settings_.lastTab < 0 || settings_.lastTab > 1) settings_.lastTab = 0;
        // too transparent hurts readability, 100 means no effect at all - clamp both ends
        if (settings_.opacity < 40)  settings_.opacity = 40;
        if (settings_.opacity > 100) settings_.opacity = 100;
        if (BoardModel::ParseHexColor(settings_.accent, 0) == 0) settings_.accent = L"#0B57D0";
    } else {
        lastError_ = L"设置文件读取失败（err=" + std::to_wstring((int)sres.error)
                   + L"），已用默认值继续。";
    }

    // ================================================================ 数据
    auto dres = impl_->data.TryLoad(DataPath());
    if (dres.ok()) {
        auto& D = impl_->data;

        data_.lastFetchOk     = DataNumber(D, L"lastFetchOk",     0LL);
        data_.lastFetchTry    = DataNumber(D, L"lastFetchTry",    0LL);
        data_.lastFetchFailed = DataFlag(D, L"lastFetchFailed", false);
        data_.lastError       = DataText(D, L"lastError",       L"");

        const std::wstring kUnread = L"Unread";
        if (auto unread = PeekNested(D, dRoot, kUnread)) {
            for (const auto& kv : unread->data) {
                const std::wstring k = kv.first;
                if (k.rfind(L"Ann_", 0) != 0) continue;

                // 直接把子对象条目翻出来，逐个键取值（不走封装函数，
                // 绕开本机 MSVC 在这类调用上误报 C2660 的问题）
                const auto* entry = std::get_if<std::shared_ptr<VinaStorageNestedObject>>(
                    FindIn(&unread->data, k));
                if (!entry || !*entry) continue;
                const VinaStorageObjectMap& f = (*entry)->data;

                BoardModel::AnnounceItem it;
                it.id = k.substr(4);
                {
                    std::wstring s;
                    const VinaStorageValue* v = FindIn(&f, L"title");
                    if (!v || !VariantToWString(*v, s)) continue;
                    it.title = s;
                }
                {
                    std::wstring s;
                    const VinaStorageValue* v = FindIn(&f, L"link");
                    if (v && VariantToWString(*v, s)) it.link = s;
                }
                {
                    std::wstring s;
                    const VinaStorageValue* v = FindIn(&f, L"date");
                    if (v && VariantToWString(*v, s)) it.date = s;
                }
                {
                    std::wstring s;
                    const VinaStorageValue* v = FindIn(&f, L"source");
                    if (v && VariantToWString(*v, s)) it.source = s;
                }
                {
                    long long n = 0;
                    const VinaStorageValue* v = FindIn(&f, L"firstSeen");
                    if (v && VariantToI64(*v, n)) it.firstSeen = n;
                }
                data_.unread.push_back(std::move(it));
            }
        }

        const std::wstring kTodos = L"Todos";
        if (auto todos = PeekNested(D, dRoot, kTodos)) {
            for (const auto& kv : todos->data) {
                const std::wstring k = kv.first;
                if (k.rfind(L"Todo_", 0) != 0) continue;

                const auto* entry = std::get_if<std::shared_ptr<VinaStorageNestedObject>>(
                    FindIn(&todos->data, k));
                if (!entry || !*entry) continue;
                const VinaStorageObjectMap& f = (*entry)->data;

                BoardModel::TodoItem t;
                t.id = k.substr(5);
                {
                    std::wstring s;
                    const VinaStorageValue* v = FindIn(&f, L"text");
                    if (!v || !VariantToWString(*v, s) || s.empty()) continue;
                    t.text = s;
                }
                {
                    bool b = false;
                    const VinaStorageValue* v = FindIn(&f, L"done");
                    if (v && VariantToBool(*v, b)) t.done = b;
                }
                {
                    long long n = 0;
                    const VinaStorageValue* v = FindIn(&f, L"created");
                    if (v && VariantToI64(*v, n)) t.created = n;
                }
                {
                    long long n = 0;
                    const VinaStorageValue* v = FindIn(&f, L"doneAt");
                    if (v && VariantToI64(*v, n)) t.doneAt = n;
                }
                {
                    std::wstring date;
                    const auto* v=FindIn(&f,L"dueDate");
                    if(v && VariantToWString(*v,date) && BoardSchedule::IsDate(date)) t.dueDate=date;
                    long long minute=-1;
                    v=FindIn(&f,L"dueMinute");
                    if(!t.dueDate.empty() && v && VariantToI64(*v,minute) && minute>=0 && minute<1440)
                        t.dueMinute=(int)minute;
                }
                data_.todos.push_back(std::move(t));
            }
        }

        if (auto seen = PeekNested(D, dRoot, L"Seen")) {
            std::vector<std::pair<int, std::wstring>> tmp;
            for (const auto& kv : seen->data) {
                if (kv.first.rfind(L"Seen_", 0) != 0) continue;
                const int idx = _wtoi(kv.first.c_str() + 5);
                if (const auto* v = std::get_if<std::wstring>(&kv.second))
                    tmp.emplace_back(idx, *v);
            }
            std::sort(tmp.begin(), tmp.end(),
                [](const auto& a, const auto& b) { return a.first < b.first; });
            for (auto& p : tmp) data_.seen.push_back(p.second);
        }
    } else {
        lastError_ = L"数据文件读取失败（err=" + std::to_wstring((int)dres.error)
                   + L"），已用空数据继续；原文件与备份都还在。";
    }

    knownSeenIds_.assign(data_.seen.begin(), data_.seen.end());
    SortTodos();

    // Data.vina 里有一个**游离的根对象** Unread{ }（早期版本留下来的，正确位置应该是
    // PoggetBoardDataRef 里面那个）。VinaStorage 不管"该有几个根"，读进来就原样写回去，
    // 于是它会永远赖在文件里、每次保存都被抄一遍。这里显式清掉：Data.vina 只留一个根。
    if (dres.ok()) impl_->data.RemoveRootObject(L"Unread");

    // 首次运行或完成一次旧版迁移时落盘
    if (!settingsExisted || migratedSettings) SaveSettings();

    return true;
}

// ---------------------------------------------------------------- 保存

bool BoardStore::SaveSettings() {
    auto& S = impl_->settings;
    const std::wstring root = L"PoggetBoardRef";

    S[root][L"refreshSec"] = settings_.refreshSec;
    S[root][L"windowW"]    = settings_.windowW;
    S[root][L"windowH"]    = settings_.windowH;
    S[root][L"windowX"]    = settings_.windowX;
    S[root][L"windowY"]    = settings_.windowY;
    S[root][L"lastTab"]    = settings_.lastTab;
    S[root][L"showRead"]   = settings_.showRead;
    S[root][L"desktopLayer"] = settings_.desktopLayer;
    S[root][L"autoStart"]  = settings_.autoStart;
    S[root][L"opacity"]    = settings_.opacity;
    S[root][L"accent"]     = settings_.accent;
    S[root][L"edgeHide"] = settings_.edgeHide;
    S[root][L"todoView"] = settings_.todoView;
    S[root][L"showCompleted"] = settings_.showCompleted;
    S[root][L"styleVersion"] = settings_.styleVersion;
    S[root][L"quotaGreen"] = settings_.quotaGreen;
    S[root][L"quotaAmber"] = settings_.quotaAmber;
    S[root][L"quotaRed"]   = settings_.quotaRed;

    for (const auto& key : ListUnder(S, kRootSettings, L"Quota_"))
        S[root][key].remove();
    for (size_t i = 0; i < settings_.quotas.size() && i < 12; ++i) {
        wchar_t kbuf[16]{};
        swprintf_s(kbuf, L"Quota_%02zu", i);
        const std::wstring key = kbuf;
        S[root][key][L"id"]         = settings_.quotas[i].id;
        S[root][key][L"name"]       = settings_.quotas[i].name;
        S[root][key][L"anchor"]     = std::to_wstring(settings_.quotas[i].anchor);
        S[root][key][L"periodDays"] = std::clamp(settings_.quotas[i].periodDays, 1, 60);
        S[root][key][L"enabled"]    = settings_.quotas[i].enabled;
    }

    for (const auto& key : ListUnder(S, kRootSettings, L"Source_"))
        S[root][key].remove();

    size_t n = 0;
    for (size_t i = 0; i < settings_.sources.size() && n < 8; ++i, ++n) {
        const std::wstring key = L"Source_" + std::to_wstring(n);
        S[root][key][L"name"]    = settings_.sources[i].name;
        S[root][key][L"url"]     = settings_.sources[i].url;
        S[root][key][L"enabled"] = settings_.sources[i].enabled;
    }

    auto r = S.TrySave();
    if (!r.ok()) { lastError_ = L"设置保存失败。"; lastSaveFailed_ = true; return false; }
    lastSaveFailed_ = false;
    return true;
}

bool BoardStore::SaveData() {
    ++revision_;
    auto& D = impl_->data;
    const std::wstring root = L"PoggetBoardDataRef";

    D[root][L"lastFetchOk"]     = AsInt(data_.lastFetchOk);
    D[root][L"lastFetchTry"]    = AsInt(data_.lastFetchTry);
    D[root][L"lastFetchFailed"] = data_.lastFetchFailed;
    D[root][L"lastError"]       = data_.lastError;

    const std::wstring kUnread = L"Unread";
    ClearSub(D, kUnread);
    for (const auto& it : data_.unread) {
        const std::wstring k = L"Ann_" + it.id;
        D[root][kUnread][k][L"title"]     = it.title;
        D[root][kUnread][k][L"link"]      = it.link;
        D[root][kUnread][k][L"date"]      = it.date;
        D[root][kUnread][k][L"source"]    = it.source;
        D[root][kUnread][k][L"firstSeen"] = AsInt(it.firstSeen);
    }

    const std::wstring kTodos = L"Todos";
    ClearSub(D, kTodos);
    for (const auto& t : data_.todos) {
        const std::wstring k = L"Todo_" + t.id;
        D[root][kTodos][k][L"text"]    = t.text;
        D[root][kTodos][k][L"done"]    = t.done;
        D[root][kTodos][k][L"created"] = AsInt(t.created);
        D[root][kTodos][k][L"doneAt"]  = AsInt(t.doneAt);
        D[root][kTodos][k][L"dueDate"] = t.dueDate;
        D[root][kTodos][k][L"dueMinute"] = t.dueMinute;
    }

    ClearSub(D, L"Seen");
    const size_t n = (std::min<size_t>)(data_.seen.size(), 512);
    for (size_t i = 0; i < n; ++i) {
        const std::wstring k = L"Seen_" + std::to_wstring(i);
        D[root][L"Seen"][k] = data_.seen[i];
    }

    auto r = D.TrySave();
    if (!r.ok()) { lastError_ = L"数据保存失败。"; lastSaveFailed_ = true; return false; }
    lastSaveFailed_ = false;
    return true;
}

// ---------------------------------------------------------------- 业务

int BoardStore::MergeFetched(const std::vector<BoardModel::AnnounceItem>& fetched, int64_t stamp) {
    int added = 0;
    std::unordered_set<std::wstring> have;
    have.reserve(knownSeenIds_.size() + data_.unread.size() + fetched.size());
    for (auto& s : knownSeenIds_) have.insert(s);
    for (auto& u : data_.unread)  have.insert(u.id);

    for (const auto& f : fetched) {
        if (f.id.empty()) continue;
        if (have.count(f.id)) continue;
        BoardModel::AnnounceItem it = f;
        if (it.firstSeen == 0) it.firstSeen = stamp;
        data_.unread.push_back(std::move(it));
        have.insert(f.id);
        ++added;
    }

    std::stable_sort(data_.unread.begin(), data_.unread.end(),
        [](const BoardModel::AnnounceItem& a, const BoardModel::AnnounceItem& b) {
            const int64_t da = BoardModel::ParseDateToUnix(a.date);
            const int64_t db = BoardModel::ParseDateToUnix(b.date);
            if (da != db) return da > db;
            return a.firstSeen > b.firstSeen;
        });

    data_.lastFetchTry    = stamp;
    data_.lastFetchOk     = stamp;
    data_.lastFetchFailed = false;
    data_.lastError.clear();
    return added;
}

bool BoardStore::MarkRead(const std::wstring& id) {
    auto it = std::find_if(data_.unread.begin(), data_.unread.end(),
        [&](const BoardModel::AnnounceItem& a) { return a.id == id; });
    if (it == data_.unread.end()) return false;
    data_.unread.erase(it);

    if (std::find(knownSeenIds_.begin(), knownSeenIds_.end(), id) == knownSeenIds_.end()) {
        knownSeenIds_.push_back(id);
        data_.seen.push_back(id);
        while (data_.seen.size() > BoardModel::kSeenCap)    data_.seen.erase(data_.seen.begin());
        while (knownSeenIds_.size() > BoardModel::kSeenCap) knownSeenIds_.erase(knownSeenIds_.begin());
    }
    return true;
}

int BoardStore::MarkAllRead() {
    const int n = static_cast<int>(data_.unread.size());
    for (const auto& a : data_.unread) {
        if (std::find(knownSeenIds_.begin(), knownSeenIds_.end(), a.id) == knownSeenIds_.end()) {
            knownSeenIds_.push_back(a.id);
            data_.seen.push_back(a.id);
        }
    }
    data_.unread.clear();
    while (data_.seen.size() > BoardModel::kSeenCap)    data_.seen.erase(data_.seen.begin());
    while (knownSeenIds_.size() > BoardModel::kSeenCap) knownSeenIds_.erase(knownSeenIds_.begin());
    return n;
}

std::wstring BoardStore::AddTodo(const std::wstring& text) {
    std::wstring t = text;
    const size_t b = t.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return L"";
    t = t.substr(b);
    while (!t.empty() && (t.back() == L' ' || t.back() == L'\t' || t.back() == L'\r' || t.back() == L'\n'))
        t.pop_back();
    if (t.empty()) return L"";
    if (t.size() > 500) t = t.substr(0, 500);

    BoardModel::TodoItem item;
    item.id      = BoardModel::NewId(L"");
    item.text    = t;
    item.done    = false;
    item.created = BoardModel::NowUnix();
    data_.todos.push_back(item);
    SortTodos();
    return item.id;
}

bool BoardStore::ToggleTodo(const std::wstring& id) {
    for (auto& t : data_.todos) {
        if (t.id == id) {
            t.done   = !t.done;
            t.doneAt = t.done ? BoardModel::NowUnix() : 0;
            SortTodos();
            return true;
        }
    }
    return false;
}

bool BoardStore::RemoveTodo(const std::wstring& id) {
    auto it = std::remove_if(data_.todos.begin(), data_.todos.end(),
        [&](const BoardModel::TodoItem& t) { return t.id == id; });
    if (it == data_.todos.end()) return false;
    data_.todos.erase(it, data_.todos.end());
    return true;
}

bool BoardStore::RenameTodo(const std::wstring& id, const std::wstring& text) {
    std::wstring t = text;
    const size_t b = t.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return false;
    t = t.substr(b);
    while (!t.empty() && (t.back() == L' ' || t.back() == L'\t')) t.pop_back();
    if (t.empty()) return false;
    if (t.size() > 500) t = t.substr(0, 500);
    for (auto& x : data_.todos) {
        if (x.id == id) { x.text = t; return true; }
    }
    return false;
}

bool BoardStore::SetTodoSchedule(const std::wstring& id,const std::wstring& date,int minute) {
    if((!date.empty() && !BoardSchedule::IsDate(date)) || minute < -1 || minute>1439) return false;
    for(auto& t:data_.todos) if(t.id==id) {
        t.dueDate=date; t.dueMinute=date.empty() ? -1 : minute; ++revision_; return true;
    }
    return false;
}

void BoardStore::SortTodos() {
    std::stable_sort(data_.todos.begin(), data_.todos.end(),
        [](const BoardModel::TodoItem& a, const BoardModel::TodoItem& b) {
            if (a.done != b.done) return !a.done;   // 未完成在前
            if (a.done) return a.doneAt > b.doneAt; // 完成时间新的在前
            return a.created > b.created;           // 创建时间新的在前
        });
}

void BoardStore::NoteFetchFailure(const std::wstring& reason) {
    data_.lastFetchTry    = BoardModel::NowUnix();
    data_.lastFetchFailed = true;
    data_.lastError       = reason;
}

bool BoardStore::ConsumeTrigger() {
    const std::wstring p = TriggerPath();
    const DWORD attr = GetFileAttributesW(p.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) return false;
    if (attr & FILE_ATTRIBUTE_DIRECTORY) return false;
    DeleteFileW(p.c_str());
    return true;
}

void BoardStore::ReloadSettingsFromDisk() {
    // 记下运行时状态，重新读一遍设置文件再恢复
    const int keepX = settings_.windowX, keepY = settings_.windowY;
    const int keepW = settings_.windowW, keepH = settings_.windowH;

    BoardModel::BoardSettings fresh = BoardModel::BoardSettings::Defaults();
    const std::wstring root = L"PoggetBoardRef";

    auto sres = impl_->settings.TryLoad(SettingsPath());
    if (sres.ok()) {
        auto& S = impl_->settings;
        fresh.refreshSec = RootNumber(S, L"refreshSec", fresh.refreshSec);
        fresh.lastTab    = RootNumber(S, L"lastTab",    fresh.lastTab);
        fresh.showRead   = RootFlag(S, L"showRead",   fresh.showRead);
        fresh.desktopLayer = RootFlag(S, L"desktopLayer", fresh.desktopLayer);
        fresh.autoStart  = RootFlag(S, L"autoStart",  fresh.autoStart);
        fresh.opacity    = RootNumber(S, L"opacity",  fresh.opacity);
        fresh.accent     = RootText(S, L"accent",     fresh.accent);
        fresh.edgeHide = RootFlag(S,L"edgeHide",true);
        fresh.todoView = std::clamp(RootNumber(S,L"todoView",0),0,2);
        fresh.showCompleted = RootFlag(S,L"showCompleted",false);
        fresh.styleVersion = RootNumber(S, L"styleVersion", 2);
        fresh.quotaGreen = RootText(S, L"quotaGreen", fresh.quotaGreen);
        fresh.quotaAmber = RootText(S, L"quotaAmber", fresh.quotaAmber);
        fresh.quotaRed   = RootText(S, L"quotaRed",   fresh.quotaRed);
        if (fresh.styleVersion >= 2) fresh.quotas = LoadQuotasFrom(S);

        std::vector<BoardModel::AnnounceSource> loaded;
        for (const auto& key : ListUnder(S, kRootSettings, L"Source_")) {
            const std::wstring nm  = SettingSubText(S, key, L"name", L"");
            const std::wstring url = SettingSubText(S, key, L"url",  L"");
            if (nm.empty() || url.empty()) continue;
            BoardModel::AnnounceSource src;
            src.name    = nm;
            src.url     = url;
            src.enabled = SettingSubFlag(S, key, L"enabled", true);
            loaded.push_back(std::move(src));
        }
        if (!loaded.empty()) fresh.sources = std::move(loaded);
    }

    fresh.windowX = keepX; fresh.windowY = keepY;
    fresh.windowW = keepW; fresh.windowH = keepH;
    settings_ = std::move(fresh);
}
