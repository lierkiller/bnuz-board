#include "BoardPch.hpp"
// 待办的三种视图共用原数据；仅数据版本、分钟或筛选条件变化时重建行。
#include "UiTodoTab.hpp"
#include "BoardDatePicker.hpp"
#include <numeric>

using namespace BoardTheme;

namespace {
    constexpr int kTodoInputH=34;
    constexpr int kTodoBarH=76;
    constexpr int kTodoStatusH=24;
    void TodoChip(HRT rt,float x,float y,float w,float h,const std::wstring& text,COLORREF bg,COLORREF fg,bool fill=true,bool outline=false) {
        if(fill) D2DDrawRoundRect(rt,x,y,w,h,bg,h/2.0f,1.0f);
        if(outline) D2DDrawRoundRect(rt,x,y,w,h,bg,h/2.0f,0.0f,1.0f,kOutlineVariant,1.0f);
        BoardText::Draw(rt,text,x+4,y+(h-12)/2-1,w-8,12,fg,1,DWRITE_FONT_WEIGHT_MEDIUM,true);
    }
}

void UiTodoTab::Layout(int x,int y,int cx,int cy) { x_=x;y_=y;cx_=cx;cy_=cy; }

void UiTodoTab::RebuildRows() {
    if(!store_) return;
    const auto today=BoardSchedule::TodayDate();
    const int minute=BoardSchedule::CurrentMinute(),view=store_->Settings().todoView;
    const bool showDone=store_->Settings().showCompleted;
    if(selectedDate_.empty()) { selectedDate_=today; month_=today.substr(0,7)+L"-01"; }
    if(cachedRevision_==store_->Revision() && cachedMinute_==minute && cachedDay_==today && cachedView_==view && cachedDone_==showDone) return;
    cachedRevision_=store_->Revision();cachedMinute_=minute;cachedDay_=today;cachedView_=view;cachedDone_=showDone;
    std::vector<TodoListCtl::Row> rows;doneCount_=0;pendingCount_=0;selectedCount_=0;dayCounts_.clear();
    const auto& todos=store_->Data().todos;
    std::vector<size_t> order;
    if(view==1) order=BoardSchedule::TimelineOrder(todos,today,minute);
    else { order.resize(todos.size());std::iota(order.begin(),order.end(),0); }
    for(const auto& t:todos) {
        if(t.done) ++doneCount_; else { ++pendingCount_;if(view==2 && !t.dueDate.empty())++dayCounts_[t.dueDate]; }
        if(!t.done && t.dueDate==selectedDate_)++selectedCount_;
    }
    int lastGroup=-1;
    const wchar_t* groups[]{L"逾期",L"今天",L"未来",L"未安排",L"已完成"};
    for(size_t i:order) {
        const auto& t=todos[i];
        if(t.done && !showDone)continue;
        if(view==2 && t.dueDate!=selectedDate_)continue;
        const auto group=BoardSchedule::Group(t,today,minute);
        if(view==1 && group!=lastGroup) {
            TodoListCtl::Row heading;heading.header=true;heading.height=30;
            heading.text=groups[group];heading.subColor=group==BoardSchedule::Overdue ? kError : AccentInk(accent_);
            rows.push_back(std::move(heading));lastGroup=group;
        }
        TodoListCtl::Row r;r.id=t.id;r.text=t.text;r.done=t.done;
        r.sub=t.done?L"已完成 · "+BoardModel::FormatTime(t.doneAt):BoardSchedule::Label(t);
        r.subColor=group==BoardSchedule::Overdue?kError:(t.dueDate==today&&!t.done?AccentInk(accent_):kOnSurfaceVariant);
        rows.push_back(std::move(r));
    }
    if (view == 2 && cachedMonth_ != month_) {
        cells_ = BoardSchedule::MonthCells(month_);
        cachedMonth_ = month_;
    }
    list_->SetRows2(std::move(rows));
}

void UiTodoTab::CommitInput() {
    if(!store_||!input_)return;
    const auto id=store_->AddTodo(input_->GetText());
    if(id.empty())return;
    // 月历内新增归入所选日，其他视图使用底部显式选择的日期。
    const auto date=store_->Settings().todoView==2?selectedDate_:draftDate_;
    store_->SetTodoSchedule(id,date,draftMinute_);
    store_->SaveData();input_->SetText(L"");list_->ScrollToTop();Dirty();
    input_->SetFocusFlag(false);
    if(hWnd_)InvalidateRect(hWnd_,nullptr,FALSE);
}

void UiTodoTab::ClearFinished() {
    if(!store_)return;
    std::vector<std::wstring> ids;
    for(const auto& t:store_->Data().todos)if(t.done)ids.push_back(t.id);
    for(const auto& id:ids)store_->RemoveTodo(id);
    if(!ids.empty())store_->SaveData();
}

void UiTodoTab::SetQuickDate(int daysAhead) {
    const auto date = BoardSchedule::ShiftDays(BoardSchedule::TodayDate(), daysAhead);
    if (!BoardSchedule::IsDate(date)) return;
    draftDate_ = date;
    if (store_->Settings().todoView == 2) {
        selectedDate_ = date;
        month_ = date.substr(0,7) + L"-01";
        list_->ScrollToTop();
    }
    Dirty();
    InvalidateRect(hWnd_, nullptr, FALSE);
}

void UiTodoTab::PickSchedule(const std::wstring& id) {
    // 先结束控件点击派发，再进入模态消息循环。嵌套绘制会替换按钮回调。
    pendingSchedule_=id;
    PostMessageW(hWnd_,kMsgPickSchedule,0,0);
}

void UiTodoTab::OpenPendingSchedule() {
    if(!pendingSchedule_)return;
    const auto id=*pendingSchedule_;pendingSchedule_.reset();
    if(modal_)return;
    std::wstring date=store_->Settings().todoView==2?selectedDate_:draftDate_;
    int minute=draftMinute_;
    if(!id.empty()) {
        bool found=false;
        for(const auto& t:store_->Data().todos)if(t.id==id){date=t.dueDate;minute=t.dueMinute;found=true;break;}
        if(!found)return;
    }
    input_->SetFocusFlag(false);modal_=true;
    const auto picked=BoardDatePicker::Show(hWnd_,date,minute);
    modal_=false;
    if(picked.accepted) {
        if(id.empty()) {
            draftDate_=picked.date;draftMinute_=picked.minute;
            if(store_->Settings().todoView==2 && !draftDate_.empty()) {
                selectedDate_=draftDate_;month_=draftDate_.substr(0,7)+L"-01";
            } else if(store_->Settings().todoView==2 && draftDate_.empty()) {
                store_->Settings().todoView=0;store_->SaveSettings();
            }
        } else if(store_->SetTodoSchedule(id,picked.date,picked.minute))store_->SaveData();
        Dirty();
    }
    InvalidateRect(hWnd_,nullptr,FALSE);
}

void UiTodoTab::DrawHeader(HRT rt) {
    const int view=store_->Settings().todoView;
    const float left=(float)x_+10,top=(float)y_+5;
    const int segment=(std::min)(70,(cx_-100)/3);
    const wchar_t* labels[]{L"清单",L"时间线",L"月历"};
    const COLORREF selBg = (accent_ == kPrimary) ? kPrimaryContainer : Blend(kSurface, accent_, 0.20f);
    const COLORREF selFg = (accent_ == kPrimary) ? kOnPrimaryContainer : AccentInk(accent_);
    D2DDrawRoundRect(rt,left,top,(float)(segment*3),30,kSurfaceContainerHigh,15,1);
    for(int i=0;i<3;++i)TodoChip(rt,left+i*segment+2,top+2,(float)segment-4,26,labels[i],view==i?selBg:kSurfaceContainerHigh,view==i?selFg:kOnSurfaceVariant,view==i);
    TodoChip(rt,(float)(x_+cx_-111),top,101,30,L"已完成 "+std::to_wstring(doneCount_)+(store_->Settings().showCompleted?L" ▴":L" ▾"),kSurface,kOnSurfaceVariant,true,true);
    if(view!=2)return;
    const float calY=(float)y_+44, gridTop=calY+52;
    const float col=(cx_-20)/7.0f;
    const float row=24;
    D2DDrawRoundRect(rt,left-2,calY-2,(float)cx_-16,201,kSurface,(float)kCardRad,1.0f);
    const auto title=std::to_wstring(std::stoi(month_.substr(0,4)))+L" 年 "+std::to_wstring(std::stoi(month_.substr(5,2)))+L" 月";
    BoardText::Draw(rt,title,left+6,calY+4,(float)cx_-168,15,kOnSurface,1,DWRITE_FONT_WEIGHT_SEMI_BOLD);
    TodoChip(rt,(float)x_+cx_-134,calY,30,28,L"‹",kSurfaceContainerHigh,kOnSurfaceVariant);
    TodoChip(rt,(float)x_+cx_-100,calY,54,28,L"今天",kSurfaceContainerHigh,kOnSurfaceVariant);
    TodoChip(rt,(float)x_+cx_-42,calY,30,28,L"›",kSurfaceContainerHigh,kOnSurfaceVariant);
    const wchar_t* weekdays[]{L"一",L"二",L"三",L"四",L"五",L"六",L"日"};
    for(int c=0;c<7;++c)BoardText::Draw(rt,weekdays[c],left+c*col,calY+31,col,11,kOnSurfaceVariant,1,DWRITE_FONT_WEIGHT_NORMAL,true);
    const auto today=BoardSchedule::TodayDate();
    for(int i=0;i<42;++i) {
        const auto& d=cells_[i];
        if(d.size()!=10)continue;
        const float x=left+(i%7)*col,y=gridTop+(i/7)*row;
        const bool selected=d==selectedDate_,isToday=(d==today),sameMonth=d.substr(0,7)==month_.substr(0,7);
        const float cir = 22.0f;
        const float cx0 = x + (col - cir) / 2.0f;
        if (isToday) {
            D2DDrawRoundRect(rt, cx0, y, cir, cir, accent_, cir / 2.0f, 1.0f);
        } else if (selected) {
            D2DDrawRoundRect(rt, cx0, y, cir, cir, selBg, cir / 2.0f, 1.0f);
        }
        const COLORREF numClr = isToday ? kSurface : (selected ? selFg : (sameMonth ? kOnSurface : kOutlineVariant));
        BoardText::Draw(rt,std::to_wstring(std::stoi(d.substr(8,2))),cx0,y+3,cir,12,numClr,1,(isToday||selected)?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,true);
        const auto count=dayCounts_.find(d);
        if(count!=dayCounts_.end()) {
            const auto n=count->second>9?L"9+":std::to_wstring(count->second);
            const float badgeX = x + col - 16;
            D2DDrawRoundRect(rt,badgeX,y+4,14,13,accent_,6.5f,0.90f);
            BoardText::Draw(rt,n,badgeX,y+4,14,9,kSurface,1,DWRITE_FONT_WEIGHT_SEMI_BOLD,true);
        }
    }
    const float bottom=gridTop+6*row+5;
    D2DDrawSolidRect(rt,left,bottom,(float)cx_-20,1,kOutlineVariant,0.45f);
    BoardText::Draw(rt,selectedDate_+L" · "+std::to_wstring(selectedCount_)+L" 项待办",left+2,bottom+9,(float)cx_-24,11,kOnSurfaceVariant);
}

void UiTodoTab::HeaderClick(int x,int y) {
    const int segment=(std::min)(70,(cx_-100)/3);
    if(y>=5 && y<35) {
        if(x>=10 && x<10+segment*3) {
            store_->Settings().todoView=(x-10)/segment;
            store_->SaveSettings();Dirty();list_->ScrollToTop();
        } else if(x>=cx_-111) {
            store_->Settings().showCompleted=!store_->Settings().showCompleted;
            store_->SaveSettings();Dirty();
        }
        return;
    }
    if(store_->Settings().todoView!=2)return;
    if(y>=44 && y<72) {
        const auto previousMonth = month_;
        if(x>=cx_-134 && x<cx_-104)month_=BoardSchedule::ShiftMonth(month_,-1);
        else if(x>=cx_-100 && x<cx_-46) { selectedDate_=BoardSchedule::TodayDate();month_=selectedDate_.substr(0,7)+L"-01"; }
        else if(x>=cx_-42)month_=BoardSchedule::ShiftMonth(month_,1);
        if(month_<L"1970-01-01")month_=L"1970-01-01";
        if(month_>L"2099-12-01")month_=L"2099-12-01";
        if (month_ != previousMonth && selectedDate_.compare(0,7,month_,0,7) != 0) {
            const int year = std::stoi(month_.substr(0,4));
            const int month = std::stoi(month_.substr(5,2));
            const int day = (std::min)(std::stoi(selectedDate_.substr(8,2)), BoardSchedule::DaysInMonth(year,month));
            selectedDate_ = BoardSchedule::DateOf(year,month,day);
        }
        list_->ScrollToTop();
        Dirty();return;
    }
    if(y>=96 && y<240 && x>=10 && x<cx_-10) {
        const int col=(int)((x-10)/((cx_-20)/7.0f)),row=(y-96)/24;
        const auto date=cells_[row*7+col];
        if(BoardSchedule::IsDate(date)) { selectedDate_=date;month_=date.substr(0,7)+L"-01";Dirty();list_->ScrollToTop(); }
    }
}

void UiTodoTab::Paint(HWND hWnd,HRT rt,D2DVertexUIPanel* panel) {
    hWnd_=hWnd;if(!store_)return;
    RebuildRows();
    headerHeight_=store_->Settings().todoView==2?274:44;
    header_->Set(x_,y_,cx_,headerHeight_);
    header_->draw=[this](HRT h){DrawHeader(h);};
    header_->click=[this](int x,int y){HeaderClick(x,y);InvalidateRect(hWnd_,nullptr,FALSE);};panel->Add(header_);
    const int bodyY=y_+headerHeight_,inputY=y_+cy_-kTodoBarH;
    const int bodyH=(std::max)(24,cy_-headerHeight_-kTodoBarH-(store_->Settings().todoView == 2 ? 0 : kTodoStatusH));
    list_->Set(x_+8,bodyY,cx_-16,bodyH);list_->SetAccent(accent_);
    list_->SetEmptyHint(store_->Settings().todoView==2?L"当天暂无待办":L"暂无待办");
    list_->onToggle=[this](const std::wstring& id){if(store_->ToggleTodo(id))store_->SaveData();};
    list_->onDelete=[this](const std::wstring& id){if(store_->RemoveTodo(id))store_->SaveData();};
    list_->onSchedule=[this](const std::wstring& id){PickSchedule(id);};panel->Add(list_);
    const auto summary=std::to_wstring(pendingCount_)+L" 项待办  ·  "+std::to_wstring(doneCount_)+L" 项已完成";
    if (store_->Settings().todoView != 2) BoardText::Draw(rt,summary,(float)x_+12,(float)(bodyY+bodyH+4),(float)cx_-24,11,kTextMuted);
    const int iy=inputY+7,inputW=cx_-90;
    inputRect_={x_+10,iy,inputW,kTodoInputH};
    input_->SetM3(x_+10,iy,inputW,kTodoInputH,kSurfaceContainerHigh,kOnSurface,accent_,L"写下待办，回车添加",(float)kFsBody);
    if(!inputInit_) {
        input_->Set(x_+10,iy,inputW,kTodoInputH,L"写下待办，回车添加",[this](std::wstring){CommitInput();},kSurfaceContainerHigh,kOnSurface,kFsBody);
        input_->UnfocusFlag=[](std::wstring&){return 0;};inputInit_=true;
    } else input_->Set2(x_+10,iy,inputW,kTodoInputH,kSurfaceContainerHigh,kOnSurface);
    panel->Add(input_);
    btnAdd_->Set(x_+cx_-72,iy,62,kTodoInputH,L"添加",[this](){CommitInput();},accent_,13,kSurface);panel->Add(btnAdd_);
    BoardModel::TodoItem draft;draft.dueDate=store_->Settings().todoView==2?selectedDate_:draftDate_;draft.dueMinute=draftMinute_;
    const auto draftLabel = draft.dueDate.empty() ? std::wstring(L"选择日期") : BoardSchedule::Label(draft);
    const bool showQuickDates = cx_ >= 345;
    const int dateWidth = showQuickDates ? cx_ - 190 : cx_ - 100;
    btnDate_->Set(x_+10,iy+40,dateWidth,24,draftLabel.c_str(),[this](){PickSchedule(L"");},kSurfaceContainerHigh,11,kOnSurfaceVariant);panel->Add(btnDate_);
    if (showQuickDates) {
        const int left = x_ + 14 + dateWidth;
        btnToday_->Set(left, iy+40, 42, 24, L"今天", [this](){ SetQuickDate(0); }, kSurfaceContainerHigh, 11, kOnSurfaceVariant);
        btnTomorrow_->Set(left+46, iy+40, 42, 24, L"明天", [this](){ SetQuickDate(1); }, kSurfaceContainerHigh, 11, kOnSurfaceVariant);
        panel->Add(btnToday_);
        panel->Add(btnTomorrow_);
    }
    if(doneCount_>0) {
        btnClear_->Set(x_+cx_-82,iy+40,72,24,L"清已完成",[this](){ClearFinished();},kSurfaceContainer,10,kOnSurfaceVariant);panel->Add(btnClear_);
    }
    if(wantFocus_) {input_->SetFocusFlag(true);wantFocus_=false;}
}

// ================================================================
// 打字：桌面层窗口拿不到键盘消息，所以由窗口过程直接把按键喂进来
// ================================================================

bool UiTodoTab::IsTyping() const {
    if (!input_) return false;
    return const_cast<BoardEdit*>(input_.get())->GetFocusFlag();
}

bool UiTodoTab::Wheel(int x, int y, int notches) {
    return list_ && list_->Wheel(x, y, notches);
}

void UiTodoTab::BeginTyping() {
    if (!input_) return;
    input_->SetFocusFlag(true);
    if (store_ && store_->Settings().lastTab != 1) {
        // 理论上不会走到（输入框只在待办页可见），保险起见切到待办页
        store_->Settings().lastTab = 1;
    }
}

bool UiTodoTab::HandleKey(unsigned long vk) {
    if (!input_) return false;

    // 拿到当前文本与光标位置。VinaEdit 的光标/选区是私有的，这里只做
    // "末尾追加 / 退格 / 提交"这三种最必要的编辑 —— 足够写待办，也不碰它的内部状态。
    std::wstring text = input_->GetText();

    switch (vk) {
    case VK_BACK:
        if (!text.empty()) {
            text.pop_back();
            input_->SetText(text);
            if (hWnd_) InvalidateRect(hWnd_, nullptr, FALSE);
        }
        return true;
    case VK_RETURN:
        CommitInput();
        return true;
    case VK_ESCAPE:
        input_->SetFocusFlag(false);
        if (hWnd_) InvalidateRect(hWnd_, nullptr, FALSE);
        return true;
    default:
        return false;
    }
}

bool UiTodoTab::HandleChar(wchar_t ch) {
    if (!input_) return false;
    if (ch < 32) return false;          // 控制字符交给 HandleKey

    std::wstring text = input_->GetText();
    if (text.size() >= 200) return true;  // 别让待办长到离谱
    text.push_back(ch);
    input_->SetText(text);
    if (hWnd_) InvalidateRect(hWnd_, nullptr, FALSE);
    return true;
}
