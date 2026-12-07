// 本地 HTTP 服务模拟成功、超时及取消；不访问校园网或互联网。
#include <winsock2.h>
#include <ws2tcpip.h>
#include "../src/AnnounceFeed.hpp"
#include <future>
#include <thread>
#include <fstream>
#include <filesystem>
#include <iostream>
#pragma comment(lib,"ws2_32.lib")

struct LocalServer {
    SOCKET listener=INVALID_SOCKET;
    HANDLE accepted=CreateEventW(nullptr,TRUE,FALSE,nullptr),release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    unsigned short port=0;std::thread worker;
    LocalServer(std::string body,bool stall) {
        listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        bind(listener,(sockaddr*)&address,sizeof(address));listen(listener,1);
        int len=sizeof(address);getsockname(listener,(sockaddr*)&address,&len);port=ntohs(address.sin_port);
        worker=std::thread([this,body=std::move(body),stall] {
            SOCKET client=accept(listener,nullptr,nullptr);if(client==INVALID_SOCKET)return;
            char request[4096]{};recv(client,request,sizeof(request),0);SetEvent(accepted);
            if(stall)WaitForSingleObject(release,5000);
            else {
                const std::string response="HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: "+std::to_string(body.size())+"\r\nConnection: close\r\n\r\n"+body;
                size_t at=0;
                while(at<response.size()) {int sent=send(client,response.data()+at,(int)(response.size()-at),0);if(sent<=0)break;at+=sent;}
            }
            shutdown(client,SD_BOTH);closesocket(client);
        });
    }
    std::wstring Url() const {return L"http://127.0.0.1:"+std::to_wstring(port)+L"/tzgg/index.htm";}
    ~LocalServer(){SetEvent(release);closesocket(listener);if(worker.joinable())worker.join();CloseHandle(accepted);CloseHandle(release);}
};
int main() {
    WSADATA w{};WSAStartup(MAKEWORD(2,2),&w);
    int failures=0,checks=0;
    auto check=[&](bool ok,const char* message){++checks;if(!ok){++failures;std::cout<<"FAIL: "<<message<<'\n';}};
    {
        std::ifstream file(std::filesystem::path(__FILE__).parent_path()/"sample-tzgg.html",std::ios::binary);
        std::string body((std::istreambuf_iterator<char>(file)),{});
        LocalServer server(body,false);
        const auto result=AnnounceFeed::FetchPage(server.Url(),L"本地验证",20,3000);
        check(result.ok && result.items.size()==20,"async HTTP success and parser");
    }
    {
        LocalServer server("",true);
        const auto began=GetTickCount64();
        const auto result=AnnounceFeed::FetchPage(server.Url(),L"本地验证",20,300);
        check(!result.ok && GetTickCount64()-began<1500,"total request timeout");
    }
    {
        LocalServer server("",true);
        auto cancellation=std::make_shared<AnnounceFeed::Cancellation>();
        auto result=std::async(std::launch::async,[&]{return AnnounceFeed::FetchPage(server.Url(),L"本地验证",20,15000,cancellation);});
        check(WaitForSingleObject(server.accepted,4000)==WAIT_OBJECT_0,"request began");
        const auto began=GetTickCount64();cancellation->Cancel();
        check(result.wait_for(std::chrono::milliseconds(1200))==std::future_status::ready,"cancel wakes waiting request");
        check(!result.get().ok && GetTickCount64()-began<1500,"cancel completes promptly");
    }
    WSACleanup();std::cout<<checks<<" checks, "<<failures<<" failures\n";return failures?1:0;
}
