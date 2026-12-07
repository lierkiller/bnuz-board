// AnnounceFeed.hpp - 公告抓取（WinHTTP，零第三方依赖）
//
// 设计要点：
//   * 传输层用 Windows 自带的 WinHTTP —— 不引 libcurl/libgit2，exe 体积不受影响。
//     好处：自动走系统代理设置、证书校验交给系统、无外部依赖需要分发。
//   * 解析不引 HTML 解析库。教务部列表页结构极稳定，直接扫 <li class="line">，
//     另外准备两条备用规则，页面小改版时按顺序退化，不用改代码。
//   * WinHTTP 异步请求由后台任务等待事件，可取消且有整体超时；不阻塞主界面。
//
// 实测（2026-10-02）：
//   GET https://jwb.bnuzh.edu.cn/tzgg/index.htm
//   -> 200 / text/html / charset=UTF-8 / 37231 bytes / <li class="line"> × 20
//   -> 当前页 1/54，共 1070 篇
#pragma once

#include "BoardPch.hpp"
#ifndef POGGETBOARD_ANNOUNCEFEED_HPP
#define POGGETBOARD_ANNOUNCEFEED_HPP

#include "BoardModel.hpp"

#include <Windows.h>

#include <string>
#include <vector>

namespace AnnounceFeed {
    // GUI 销毁时唤醒后台网络等待，不依靠等待所有服务器超时。
    struct Cancellation {
        HANDLE event=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        ~Cancellation(){if(event)CloseHandle(event);}
        void Cancel(){if(event)SetEvent(event);}
        bool Cancelled() const {return event && WaitForSingleObject(event,0)==WAIT_OBJECT_0;}
    };

    struct FetchResult {
        bool ok = false;
        std::vector<BoardModel::AnnounceItem> items;
        std::wstring error;      // 失败原因（短句，直接显示给用户）
        int  httpStatus = 0;
        DWORD win32Error = 0;
    };

    // 抓一个列表页并解析出公告。
    //   url     : 列表页地址
    //   source  : 来源显示名（写进每条公告）
    //   limit   : 最多取多少条
    //   timeoutMs: 单次请求总超时
    FetchResult FetchPage(const std::wstring& url,
                          const std::wstring& source,
                          int limit = BoardModel::kFetchPageLimit,
                          int timeoutMs = 15000,
                          std::shared_ptr<Cancellation> cancellation = {});

    // 只做解析，不联网。给单元测试和"离线复现"用。
    //   pageUrl: 用于把相对链接解析成绝对地址
    std::vector<BoardModel::AnnounceItem>
    ParseListHtml(const std::string& utf8Html,
                  const std::wstring& pageUrl,
                  const std::wstring& source,
                  int limit = BoardModel::kFetchPageLimit);

} // namespace AnnounceFeed

#endif // POGGETBOARD_ANNOUNCEFEED_HPP
