// 日期以本地日历日期保存，全天任务不强制转换成午夜时间戳。
#pragma once
#include "BoardModel.hpp"
#include <array>
#include <ctime>
#include <numeric>

namespace BoardSchedule {
    inline int DaysInMonth(int y, int m) {
        const int days[]{31,28,31,30,31,30,31,31,30,31,30,31};
        if (m<1 || m>12) return 0;
        return days[m-1]+(m==2 && y%4==0 && (y%100!=0 || y%400==0));
    }
    inline bool IsDate(const std::wstring& s) {
        if (s.size()!=10 || s[4]!=L'-' || s[7]!=L'-') return false;
        for (size_t i=0;i<s.size();++i) if (i!=4 && i!=7 && (s[i]<L'0' || s[i]>L'9')) return false;
        const int y=std::stoi(s.substr(0,4)), m=std::stoi(s.substr(5,2)), d=std::stoi(s.substr(8,2));
        return y>=1970 && y<=2099 && d>=1 && d<=DaysInMonth(y,m);
    }
    inline std::wstring DateOf(int y,int m,int d) {
        wchar_t s[16]{}; swprintf_s(s,L"%04d-%02d-%02d",y,m,d); return s;
    }
    inline std::wstring TodayDate() {
        SYSTEMTIME s{}; GetLocalTime(&s); return DateOf(s.wYear,s.wMonth,s.wDay);
    }
    inline int CurrentMinute() {
        SYSTEMTIME s{}; GetLocalTime(&s); return s.wHour*60+s.wMinute;
    }
    inline std::wstring ShiftDays(const std::wstring& s,int offset) {
        if (!IsDate(s)) return L"";
        SYSTEMTIME t{};t.wYear=(WORD)std::stoi(s.substr(0,4));t.wMonth=(WORD)std::stoi(s.substr(5,2));t.wDay=(WORD)std::stoi(s.substr(8,2));
        FILETIME f{};if(!SystemTimeToFileTime(&t,&f))return L"";
        ULARGE_INTEGER n{};n.LowPart=f.dwLowDateTime;n.HighPart=f.dwHighDateTime;
        // 这里只计算日历天数，不把日期当成本地时刻；支持月历旁格跨到 1969 年。
        n.QuadPart+=(int64_t)offset*864000000000LL;
        f.dwLowDateTime=n.LowPart;f.dwHighDateTime=n.HighPart;
        if(!FileTimeToSystemTime(&f,&t))return L"";
        return DateOf(t.wYear,t.wMonth,t.wDay);
    }
    inline std::wstring ShiftMonth(const std::wstring& s,int offset) {
        if (!IsDate(s)) return L"";
        int m=std::stoi(s.substr(0,4))*12+std::stoi(s.substr(5,2))-1+offset;
        return DateOf(m/12,m%12+1,1);
    }
    inline std::array<std::wstring,42> MonthCells(const std::wstring& month) {
        std::array<std::wstring,42> out{};
        if (!IsDate(month)) return out;
        const std::wstring first=month.substr(0,7)+L"-01";
        tm t{}; t.tm_year=std::stoi(first.substr(0,4))-1900; t.tm_mon=std::stoi(first.substr(5,2))-1;
        t.tm_mday=1; t.tm_hour=12; t.tm_isdst=-1; _mktime64(&t);
        const int leading=(t.tm_wday+6)%7;
        for(int i=0;i<42;++i) out[i]=ShiftDays(first,i-leading);
        return out;
    }
    enum GroupKind { Overdue, Today, Future, Unscheduled, Completed };
    inline GroupKind Group(const BoardModel::TodoItem& t,const std::wstring& today,int minute) {
        if (t.done) return Completed;
        if (t.dueDate.empty()) return Unscheduled;
        if (t.dueDate<today || (t.dueDate==today && t.dueMinute>=0 && t.dueMinute<minute)) return Overdue;
        return t.dueDate==today ? Today : Future;
    }
    inline std::vector<size_t> TimelineOrder(const std::vector<BoardModel::TodoItem>& todos,const std::wstring& today,int minute) {
        std::vector<size_t> ids(todos.size()); std::iota(ids.begin(),ids.end(),0);
        std::stable_sort(ids.begin(),ids.end(),[&](size_t a,size_t b) {
            const auto& x=todos[a]; const auto& y=todos[b];
            auto gx=Group(x,today,minute),gy=Group(y,today,minute);
            if(gx!=gy) return gx<gy;
            if(gx==Completed) return x.doneAt>y.doneAt;
            if(x.dueDate!=y.dueDate) return x.dueDate<y.dueDate;
            if(x.dueMinute!=y.dueMinute) return (x.dueMinute<0?1440:x.dueMinute)<(y.dueMinute<0?1440:y.dueMinute);
            return x.created>y.created;
        }); return ids;
    }
    inline std::wstring Label(const BoardModel::TodoItem& t) {
        if(t.dueDate.empty()) return L"未安排";
        std::wstring s=t.dueDate;
        if(t.dueMinute>=0) { wchar_t b[12]{}; swprintf_s(b,L" %02d:%02d",t.dueMinute/60,t.dueMinute%60); s+=b; }
        else s+=L" · 全天";
        return s;
    }
}
