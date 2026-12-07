// 日期、贴边边界与持久化回归；所有存储必须指向隔离数据目录。
#include "../src/BoardSchedule.hpp"
#include "../src/BoardDock.hpp"
#include "../src/BoardStore.hpp"
#include "../src/BoardQuota.hpp"
#include <iostream>

int wmain() {
    std::cout << std::unitbuf;
    int fails = 0, checks = 0;
    auto check = [&](bool value, const char* name) {
        ++checks; std::cout << "CHECK: " << name << '\n';
        if (!value) { ++fails; std::cout << "FAIL: " << name << '\n'; }
    };
    using namespace BoardSchedule;
    check(IsDate(L"2028-02-29"), "leap day");
    check(!IsDate(L"2026-02-29") && !IsDate(L"2026-04-31"), "invalid dates");
    check(!IsDate(L"2026-1-01") && !IsDate(L"2026-01-01x"), "strict format");
    check(ShiftDays(L"2026-12-31", 1) == L"2027-01-01", "year boundary");
    check(ShiftDays(L"2028-03-01", -1) == L"2028-02-29", "leap boundary");
    check(ShiftMonth(L"2026-12-01", 1) == L"2027-01-01", "month navigation");
    const auto cells = MonthCells(L"2026-11-01");
    check(cells.size() == 42 && cells.front() == L"2026-10-26" && cells.back() == L"2026-12-06", "monday calendar grid");
    const auto epochCells=MonthCells(L"1970-01-01");
    check(epochCells.front()==L"1969-12-29" && epochCells.back()==L"1970-02-08","minimum month has no empty dates");
    BoardModel::TodoItem t;
    check(Group(t, L"2026-10-30", 600) == Unscheduled, "legacy unscheduled");
    t.dueDate = L"2026-10-29";
    check(Group(t, L"2026-10-30", 600) == Overdue, "past day overdue");
    t.dueDate = L"2026-10-30";
    check(Group(t, L"2026-10-30", 1439) == Today, "all day valid until midnight");
    t.dueMinute = 599;
    check(Group(t, L"2026-10-30", 600) == Overdue, "past minute overdue");
    t.dueMinute = 600;
    check(Group(t, L"2026-10-30", 600) == Today, "due minute inclusive");
    t.dueDate = L"2026-10-31";
    check(Group(t, L"2026-10-30", 600) == Future, "future day");
    t.done = true;
    check(Group(t, L"2026-10-30", 600) == Completed, "completed never overdue");
    std::vector<BoardModel::TodoItem> items(3);
    items[0].dueDate=L"2026-11-02"; items[1].dueDate=L"2026-10-31";
    auto order = TimelineOrder(items, L"2026-10-30", 600);
    check(order[0] == 1 && order[1] == 0 && order[2] == 2, "timeline earliest first");
    using namespace BoardDock;
    check(CoversMonitor({0,0,1920,1080},{0,0,1920,1080}),"borderless fullscreen suppresses hover");
    check(!CoversMonitor({0,0,1920,1040},{0,0,1920,1080}),"maximized work area is not fullscreen");
    check(!CoversMonitor({0,0,1920,1080},{-1920,0,0,1080}),"fullscreen on another monitor is ignored");
    check(CoversMonitor({-1920,0,0,1080},{-1920,0,0,1080}),"negative monitor fullscreen");
    RECT area{-1920, 0, 0, 1080}, box{-1915, 100, -1475, 660};
    auto dock = Snap(box, area, 18);
    check(dock.edge == Left && dock.expanded.left == -1920, "negative monitor snap");
    auto strip = Collapsed(dock.expanded, dock.edge, 8);
    check(strip.right-strip.left == 8 && strip.left == -1920, "collapsed stays on monitor");
    box = {-445,100,-5,660}; dock = Snap(box,area,18);
    strip = Collapsed(dock.expanded,dock.edge,8);
    check(dock.edge == Right && strip.right == 0 && strip.left == -8, "right strip");
    box = {-1000,8,-560,568}; dock=Snap(box,area,18);
    check(dock.edge==Top && dock.expanded.top==0, "top snap");
    box = {-1000,100,-560,660};
    check(Snap(box,area,18).edge==None, "free window");
    RECT positiveArea{0,0,1920,1080}, corner{4,3,444,563};
    auto cornerDock=Snap(corner,positiveArea,18);
    check(cornerDock.edge==Top, "nearest edge at corner");
    auto topStrip=Collapsed(cornerDock.expanded,cornerDock.edge,8);
    check(topStrip.top==0 && topStrip.bottom==8 && topStrip.right-topStrip.left==440,"top strip preserves width");
    check(AnimateExtent(8,440,0,200)==8 && AnimateExtent(8,440,200,200)==440,"animation exact endpoints");
    check(AnimateExtent(8,440,100,200)>8 && AnimateExtent(8,440,100,200)<440,"animation has intermediate frames");
    int previous=8;bool monotonic=true;
    for(int elapsed=0;elapsed<=220;elapsed+=5){const int value=AnimateExtent(8,440,elapsed,200);monotonic=monotonic&&value>=previous&&value<=440;previous=value;}
    check(monotonic,"opening animation monotonic and bounded");
    previous=440;monotonic=true;
    for(int elapsed=0;elapsed<=180;elapsed+=5){const int value=AnimateExtent(440,8,elapsed,160);monotonic=monotonic&&value<=previous&&value>=8;previous=value;}
    check(monotonic,"closing animation monotonic and bounded");
    const int interrupted=AnimateExtent(440,8,60,160);
    check(AnimateExtent(interrupted,440,0,120)==interrupted,"animation reversal starts at current extent");
    const auto rightFrame=Reveal(RECT{-440,100,0,660},Right,120);
    check(rightFrame.left==-120 && rightFrame.right==0 && rightFrame.bottom==660,"right animation clipped to monitor");
    const auto leftFrame=Reveal(RECT{-1920,100,-1480,660},Left,120);
    check(leftFrame.left==-1920 && leftFrame.right==-1800,"left animation clipped to monitor");
    const auto topFrame=Reveal(RECT{50,0,490,560},Top,150);
    check(topFrame.top==0 && topFrame.bottom==150 && topFrame.right==490,"top animation viewport");
    check(ContentOffset(Left,440,560,120).x==-320 && ContentOffset(Right,440,560,120).x==0,"slide preserves full content layout");
    check(ContentOffset(Top,440,560,150).y==-410,"top content slides from edge");
    t.done=false;t.dueDate=L"2026-10-30";t.dueMinute=1439;
    check(Group(t,L"2026-10-31",0)==Overdue,"overdue across midnight");

    {
        using namespace BoardQuota;
        Timer q; q.anchor = 1'000'000; q.periodDays = 7;
        check(NextReset(q, 1'000'000) == 1'000'000 + 604800, "reset exactly at anchor rolls forward");
        check(NextReset(q, 1'000'000 + 604800*3 + 5) == 1'000'000 + 604800*4, "multi period roll");
        check(NextReset(q, 1'000'000 - 10) == 1'000'000, "future anchor");
        const int64_t farPast = 1'000'000 - 604800LL*2 - 1;
        check(Remaining(q, farPast) > 0 && Remaining(q, farPast) <= 604800, "remaining within one period");
        check(AnchorFromNextReset(2'000'000, 7) == 2'000'000 - 604800, "anchor from next reset");
        { Timer q5; q5.periodDays = 5; q5.anchor = AnchorFromNextReset(2'000'000, 5); check(NextReset(q5, 2'000'000 - 100) == 2'000'000, "anchor roundtrip custom period"); }
        q.periodDays = 0; check(PeriodSec(q) == 86400, "period clamp low");
        q.periodDays = 999; check(PeriodSec(q) == 60LL*86400, "period clamp high");
        Palette p;
        check(ColorFor(604800*2, p) == p.green && ColorFor(604800, p) == p.green, "green at 7d+");
        check(ColorFor(86400, p) == p.amber, "amber at 1d");
        check(ColorFor(3600, p) == p.red && ColorFor(10, p) == p.red, "red at 1h-");
        check(GetGValue(ColorFor(3*86400, p)) != GetGValue(p.green), "blends between 7d and 1d");
        check(ColorFor(6*3600, p) != p.amber && ColorFor(6*3600, p) != p.red, "blends between 1d and 1h");
        check(IsUrgent(3599) && !IsUrgent(3600), "urgent boundary");
        check(IsUnderDay(86399) && !IsUnderDay(86400), "under day boundary");
        check(FormatRemaining(3*86400 + 14*3600 + 59) == L"3天 14小时", "format days");
        check(FormatRemaining(5*3600 + 42*60 + 17) == L"05:42:17", "format clock");
        check(FormatRemaining(86399) == L"23:59:59", "format just under a day");
        const int64_t nowQ = BoardModel::NowUnix();
        check(FormatResetAt(nowQ + 60, nowQ).rfind(L"今天 ", 0) == 0 || FormatResetAt(nowQ + 60, nowQ).rfind(L"明天 ", 0) == 0, "format reset near");
    }

    wchar_t dataDir[32768]{};
    if (!GetEnvironmentVariableW(L"POGGET_BOARD_DATA_DIR",dataDir,32768)) {
        std::cout << "FAIL: isolated data directory required\n"; return 2;
    }
    std::wstring firstId;
    {
        BoardStore s; check(s.Load(), "store load");
        s.Data().todos.clear();
        firstId=s.AddTodo(L"日期回归");
        check(s.SetTodoSchedule(firstId,L"2028-02-29", 1439), "assign date");
        check(!s.SetTodoSchedule(firstId,L"2026-02-29",0), "reject bad schedule");
        check(!s.SetTodoSchedule(firstId,L"2028-02-29",1440), "reject bad minute");
        check(s.SaveData(), "save schedule");
        s.Settings().todoView=2; s.Settings().edgeHide=false;
        check(s.SaveSettings(), "save new preferences");
    }
    {
        BoardStore s; check(s.Load(), "reload schedule");
        check(s.Data().todos.size()==1 && s.Data().todos[0].dueDate==L"2028-02-29" && s.Data().todos[0].dueMinute==1439, "schedule roundtrip");
        check(s.Settings().todoView==2 && !s.Settings().edgeHide, "preference roundtrip");
        check(s.SetTodoSchedule(firstId,L"",-1) && s.SaveData(), "remove schedule");
    }
    {
        // 缺字段与手工写错日期的旧数据均应保留任务本身，降级为未安排。
        const std::wstring fixture=std::wstring(dataDir)+L"\\Data.vina";
        const char* text="PoggetBoardDataRef{Todos{Todo_legacy{text:\"legacy\",done:false,created:123},Todo_bad{text:\"invalid\",done:false,dueDate:\"2026-02-29\",dueMinute:9999}}}";
        HANDLE f=CreateFileW(fixture.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        DWORD wrote=0;
        if(f!=INVALID_HANDLE_VALUE) {WriteFile(f,text,(DWORD)strlen(text),&wrote,nullptr);CloseHandle(f);}
        check(wrote>0,"legacy fixture written");
        BoardStore s;check(s.Load(),"legacy load");
        check(s.Data().todos.size()==2,"legacy rows retained");
        bool unscheduled=true;
        for(const auto& item:s.Data().todos)unscheduled=unscheduled&&item.dueDate.empty()&&item.dueMinute==-1;
        check(unscheduled,"missing and invalid dates become unscheduled");
        check(!s.SetTodoSchedule(L"missing",L"2026-10-30",0),"unknown id rejected");
    }
    {
        // Task 2: 旧版 Board.vina 迁移与额度持久化
        const std::wstring migDir = std::wstring(dataDir) + L"\\mig";
        CreateDirectoryW(migDir.c_str(), nullptr);
        const std::wstring oldDir = dataDir;
        SetEnvironmentVariableW(L"POGGET_BOARD_DATA_DIR", migDir.c_str());
        const std::wstring sfile = migDir + L"\\Board.vina";
        const char* legacySettings = "PoggetBoardRef{windowW:440,windowH:560,accent:\"#EB9B91\",edgeHide:true}";
        HANDLE f = CreateFileW(sfile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD wrote = 0;
        if (f != INVALID_HANDLE_VALUE) { WriteFile(f, legacySettings, (DWORD)strlen(legacySettings), &wrote, nullptr); CloseHandle(f); }
        {
            BoardStore s; check(s.Load(), "legacy settings load");
            const auto& cfg = s.Settings();
            check(cfg.quotas.size() == 2 && cfg.quotas[0].name == L"GPT" && cfg.quotas[1].name == L"Gemini", "legacy gets default quotas");
            check(cfg.accent == L"#0B57D0", "pink accent migrated");
            check(cfg.windowH >= 620, "height bumped");
            check(cfg.styleVersion == 2, "style version stamped");
            s.Settings().windowH = 500;
            s.Settings().quotas.clear();
            check(s.SaveSettings(), "save cleared quotas");
        }
        {
            BoardStore s; check(s.Load(), "reload after migration");
            check(s.Settings().windowH == 500 && s.Settings().quotas.empty(), "legacy migration once");
            BoardQuota::Timer claude{ L"q1", L"Claude", 1'900'000'000LL, 5, true };
            s.Settings().quotas.push_back(claude);
            check(s.SaveSettings(), "save quota roundtrip");
        }
        {
            BoardStore s; check(s.Load(), "reload quota roundtrip");
            const auto& q = s.Settings().quotas;
            check(q.size() == 1 && q[0].id == L"q1" && q[0].name == L"Claude" && q[0].anchor == 1'900'000'000LL && q[0].periodDays == 5 && q[0].enabled, "quota roundtrip");
        }
        const char* customAccent = "PoggetBoardRef{windowW:440,windowH:560,accent:\"#00AA88\",edgeHide:true}";
        f = CreateFileW(sfile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) { WriteFile(f, customAccent, (DWORD)strlen(customAccent), &wrote, nullptr); CloseHandle(f); }
        {
            BoardStore s; check(s.Load(), "custom accent load");
            check(s.Settings().accent == L"#00AA88", "custom accent kept");
        }
        SetEnvironmentVariableW(L"POGGET_BOARD_DATA_DIR", oldDir.c_str());
    }
    std::cout << checks << " checks, " << fails << " failures\n";
    return fails ? 1 : 0;
}
