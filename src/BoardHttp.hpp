// WinHTTP 异步句柄配合事件等待：可取消、总时限固定，退出不等待远端服务器。
#pragma once
#include "AnnounceFeed.hpp"
#include <winhttp.h>

namespace BoardHttp {
    struct Progress {
        HANDLE ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        HANDLE closed=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        DWORD error=0,available=0,read=0;
        ~Progress(){if(ready)CloseHandle(ready);if(closed)CloseHandle(closed);}
    };
    inline void CALLBACK Status(HINTERNET,DWORD_PTR context,DWORD status,LPVOID info,DWORD length) {
        auto* p=reinterpret_cast<Progress*>(context);if(!p)return;
        if(status==WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING){SetEvent(p->closed);return;}
        if(status==WINHTTP_CALLBACK_STATUS_REQUEST_ERROR)p->error=static_cast<WINHTTP_ASYNC_RESULT*>(info)->dwError;
        else if(status==WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE)p->available=*static_cast<DWORD*>(info);
        else if(status==WINHTTP_CALLBACK_STATUS_READ_COMPLETE)p->read=length;
        else if(status!=WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE && status!=WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE)return;
        SetEvent(p->ready);
    }
    struct Handles {
        HINTERNET session=nullptr,connection=nullptr,request=nullptr;
        Progress* progress=nullptr;bool notifications=false;
        ~Handles() {
            if(request) {
                WinHttpCloseHandle(request);
                // HANDLE_CLOSING 是最后一次回调，必须等它后才能释放上下文与读取缓冲。
                if(notifications)WaitForSingleObject(progress->closed,INFINITE);
            }
            if(connection)WinHttpCloseHandle(connection);
            if(session)WinHttpCloseHandle(session);
        }
    };
    inline bool GetOnce(DWORD accessType,const std::wstring& url,int timeout,std::string& raw,int& status,
                        std::wstring& error,DWORD& winErr,const std::shared_ptr<AnnounceFeed::Cancellation>& cancellation) {
        raw.clear();status=0;winErr=0;
        if(cancellation && cancellation->Cancelled()){error=L"已取消更新";return false;}
        URL_COMPONENTS parts{};parts.dwStructSize=sizeof(parts);parts.dwHostNameLength=(DWORD)-1;
        parts.dwUrlPathLength=(DWORD)-1;parts.dwExtraInfoLength=(DWORD)-1;
        if(!WinHttpCrackUrl(url.c_str(),(DWORD)url.size(),0,&parts)){error=L"公告地址无效";return false;}
        const std::wstring host(parts.lpszHostName,parts.dwHostNameLength);
        std::wstring path(parts.lpszUrlPath,parts.dwUrlPathLength);
        if(parts.dwExtraInfoLength)path.append(parts.lpszExtraInfo,parts.dwExtraInfoLength);
        if(path.empty())path=L"/";
        std::string body;
        Progress progress;
        Handles h;h.progress=&progress;
        if(!progress.ready || !progress.closed){error=L"网络等待组件初始化失败";return false;}
        h.session=WinHttpOpen(L"PoggetBoard/2.0",accessType,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,WINHTTP_FLAG_ASYNC);
        if(!h.session){error=L"网络组件初始化失败";return false;}
        WinHttpSetTimeouts(h.session,timeout,timeout,timeout,timeout);
        h.connection=WinHttpConnect(h.session,host.c_str(),parts.nPort,0);
        if(!h.connection){error=L"无法连接公告服务器";return false;}
        h.request=WinHttpOpenRequest(h.connection,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,
            parts.nScheme==INTERNET_SCHEME_HTTPS?WINHTTP_FLAG_SECURE:0);
        if(!h.request){error=L"无法创建公告请求";return false;}
        DWORD_PTR context=reinterpret_cast<DWORD_PTR>(&progress);
        if(!WinHttpSetOption(h.request,WINHTTP_OPTION_CONTEXT_VALUE,&context,sizeof(context)) ||
           WinHttpSetStatusCallback(h.request,Status,WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS|WINHTTP_CALLBACK_FLAG_HANDLES,0)==WINHTTP_INVALID_STATUS_CALLBACK) {
            error=L"无法初始化可取消请求";return false;
        }
        h.notifications=true;
        DWORD protocols=WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
        protocols|=WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif
        WinHttpSetOption(h.request,WINHTTP_OPTION_SECURE_PROTOCOLS,&protocols,sizeof(protocols));
        const auto started=GetTickCount64();
        auto wait=[&](BOOL began) {
            if(!began) {error=L"网络请求失败（"+std::to_wstring(GetLastError())+L"）";return false;}
            const auto elapsed=GetTickCount64()-started;
            if(elapsed>=(ULONGLONG)timeout){error=L"公告更新超时";return false;}
            HANDLE events[]{progress.ready,cancellation?cancellation->event:nullptr};
            const DWORD n=events[1]?2:1;
            const DWORD result=WaitForMultipleObjects(n,events,FALSE,(DWORD)(timeout-elapsed));
            if(result==WAIT_OBJECT_0+1){error=L"已取消更新";return false;}
            if(result!=WAIT_OBJECT_0){error=L"公告更新超时";return false;}
            if(progress.error){winErr=progress.error;error=L"网络连接失败（"+std::to_wstring(progress.error)+L"）";return false;}
            return true;
        };
        const wchar_t* headers=L"Accept: text/html,application/xhtml+xml,*/*\r\nAccept-Language: zh-CN,zh;q=0.9\r\n";
        if(!wait(WinHttpSendRequest(h.request,headers,(DWORD)-1,WINHTTP_NO_REQUEST_DATA,0,0,context)))return false;
        if(!wait(WinHttpReceiveResponse(h.request,nullptr)))return false;
        DWORD value=0,length=sizeof(value);
        if(!WinHttpQueryHeaders(h.request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&value,&length,WINHTTP_NO_HEADER_INDEX)) {
            error=L"无法读取服务器响应";return false;
        }
        status=(int)value;
        if(value!=200){error=L"服务器返回 HTTP "+std::to_wstring(value);return false;}
        constexpr size_t limit=4u*1024u*1024u;
        while(body.size()<limit) {
            if(!wait(WinHttpQueryDataAvailable(h.request,nullptr)))return false;
            if(!progress.available)break;
            const auto want=(DWORD)(std::min<size_t>)(progress.available,limit-body.size());
            const auto old=body.size();body.resize(old+want);
            if(!wait(WinHttpReadData(h.request,body.data()+old,want,nullptr)))return false;
            body.resize(old+progress.read);
            if(!progress.read)break;
        }
        raw=std::move(body);return true;
    }

    inline bool Get(const std::wstring& url,int timeout,std::string& raw,int& status,
                    std::wstring& error,const std::shared_ptr<AnnounceFeed::Cancellation>& cancellation) {
        DWORD winErr=0;
        if(GetOnce(WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,url,timeout,raw,status,error,winErr,cancellation)) return true;
        // 代理开启或切换导致 12029/12002 时，自动退回直连重试一次（校园网不走梯子）
        if((winErr==ERROR_WINHTTP_CANNOT_CONNECT || winErr==ERROR_WINHTTP_TIMEOUT) &&
           (!cancellation || !cancellation->Cancelled())) {
            DWORD directErr=0;
            std::wstring directMsg;
            if(GetOnce(WINHTTP_ACCESS_TYPE_NO_PROXY,url,timeout,raw,status,directMsg,directErr,cancellation)) {
                error.clear();
                return true;
            }
        }
        return false;
    }
}
