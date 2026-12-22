/**
 * Выбор интерфейса Windows и локальная диагностика Winsock. Пакеты теста
 * адресуются только IP собственного ПК. Внешние сервисы не опрашиваются.
 */
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <winrt/base.h>
#include <algorithm>
#include "network.hpp"
#pragma comment(lib,"iphlpapi.lib")
#pragma comment(lib,"ws2_32.lib")

namespace rse::net {
using namespace winrt;
namespace {
struct Winsock {
    Winsock() {
        WSADATA data{};
        check_win32(WSAStartup(MAKEWORD(2,2),&data));
    }
    ~Winsock() { WSACleanup(); }
};
struct Socket {
    SOCKET value=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    ~Socket() { if(value!=INVALID_SOCKET) closesocket(value); }
    sockaddr_in bindLocal(const std::wstring& ip,int port) const {
        sockaddr_in addr{};
        addr.sin_family=AF_INET;
        addr.sin_port=htons(static_cast<u_short>(port));
        BOOL exclusive=TRUE;
        int len=sizeof(addr);
        if(value==INVALID_SOCKET || InetPtonW(AF_INET,ip.c_str(),&addr.sin_addr)!=1 ||
           setsockopt(value,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<char*>(&exclusive),sizeof(exclusive)) ||
           bind(value,reinterpret_cast<sockaddr*>(&addr),sizeof(addr)) ||
           getsockname(value,reinterpret_cast<sockaddr*>(&addr),&len))
            throw hresult_error(E_FAIL,L"Cannot bind UDP. Check the adapter and whether the port is in use.");
        return addr;
    }
};

bool validHost(const std::wstring& host) {
    if(host.empty() || host.size()>200 || host.front()==L'-' || host.back()==L'-') return false;
    bool numeric=true;
    size_t label=0;
    wchar_t last=0;
    for(auto ch:host) {
        if(ch==L'.') {
            if(!label || last==L'-') return false;
            label=0;
        } else {
            if(!(ch>=L'0' && ch<=L'9')) {
                numeric=false;
                if(!((ch>=L'a' && ch<=L'z') || (ch>=L'A' && ch<=L'Z') || (ch==L'-' && label))) return false;
            }
            if(++label>63) return false;
        }
        last=ch;
    }
    if(!label) return false;
    if(!numeric) return true;
    IN_ADDR addr{};
    return InetPtonW(AF_INET,host.c_str(),&addr)==1 && addr.S_un.S_un_b.s_b1>0 && addr.S_un.S_un_b.s_b1<224;
}
}

std::vector<Adapter> adapters() {
    ULONG size=16384;
    std::vector<unsigned char> bytes;
    ULONG status=ERROR_BUFFER_OVERFLOW;
    for(int attempt=0;attempt<3 && status==ERROR_BUFFER_OVERFLOW;++attempt) {
        bytes.resize(size);
        status=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|
            GAA_FLAG_SKIP_DNS_SERVER,nullptr,reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data()),&size);
    }
    if(status==ERROR_NO_DATA) return {};
    check_win32(status);
    std::vector<Adapter> result;
    for(auto a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data());a;a=a->Next) {
        if(a->OperStatus!=IfOperStatusUp || a->IfType==IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for(auto entry=a->FirstUnicastAddress;entry;entry=entry->Next) {
            if(entry->DadState!=IpDadStatePreferred || entry->Address.lpSockaddr->sa_family!=AF_INET) continue;
            const auto addr=reinterpret_cast<sockaddr_in*>(entry->Address.lpSockaddr)->sin_addr;
            wchar_t ip[INET_ADDRSTRLEN]{};
            if(!InetNtopW(AF_INET,&addr,ip,INET_ADDRSTRLEN)) continue;
            const std::wstring id=to_hstring(a->AdapterName).c_str();
            result.push_back({id,std::wstring(a->FriendlyName)+L"  ·  "+ip,ip});
            break;
        }
    }
    return result;
}

std::wstring resolve(const Profile& profile) {
    if(profile.adapter.empty()) return {};
    for(auto& a:adapters()) if(a.id==profile.adapter) return a.ip;
    throw hresult_error(E_FAIL,L"Selected network is offline. Reconnect it or choose another adapter.");
}

std::wstring checkLocal(const Profile& profile,bool quake) {
    Winsock runtime;
    auto ip=resolve(profile);
    if(ip.empty()) ip=L"127.0.0.1";
    Socket receiver,sender;
    if(quake) {
        Socket probe;
        probe.bindLocal(profile.adapter.empty()?L"0.0.0.0":ip,profile.port);
    }
    auto target=receiver.bindLocal(ip,0);
    auto from=sender.bindLocal(ip,0);
    auto exchange=[](SOCKET out,SOCKET in,sockaddr_in to,sockaddr_in expected) {
        constexpr char ping[]="RSE-UDP";
        char reply[sizeof(ping)]{};
        sockaddr_in peer{};
        int len=sizeof(peer);
        DWORD timeout=150;
        if(setsockopt(in,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<char*>(&timeout),sizeof(timeout)) ||
           sendto(out,ping,sizeof(ping),0,reinterpret_cast<sockaddr*>(&to),sizeof(to))!=sizeof(ping) ||
           recvfrom(in,reply,sizeof(reply),0,reinterpret_cast<sockaddr*>(&peer),&len)!=sizeof(reply) ||
           peer.sin_addr.s_addr!=expected.sin_addr.s_addr || peer.sin_port!=expected.sin_port ||
           memcmp(reply,ping,sizeof(ping))) throw hresult_error(E_FAIL,L"Local UDP test failed.");
    };
    exchange(sender.value,receiver.value,target,from);
    exchange(receiver.value,sender.value,from,target);
    return L"Local UDP passed on "+ip+(quake?L". Port "+std::to_wstring(profile.port)+L" available.":L".")+
        L" Remote connectivity was not tested.";
}

std::wstring quakeArgs(const Profile& profile,const std::wstring& address) {
    if(profile.port<1 || profile.port>65535) throw hresult_error(E_INVALIDARG,L"Invalid local port.");
    IN_ADDR addr{};
    if(!address.empty() && InetPtonW(AF_INET,address.c_str(),&addr)!=1)
        throw hresult_error(E_INVALIDARG,L"Invalid local IPv4 address.");
    std::wstring args;
    if(!address.empty() || profile.join || profile.port!=27960)
        args=L" +set net_noipx 1 +set net_noudp 0 +set net_ip "+(address.empty()?std::wstring(L"localhost"):address)+
             L" +set net_port "+std::to_wstring(profile.port);
    if(profile.join) {
        auto colon=profile.server.find(L':');
        if(!validHost(profile.server.substr(0,colon)))
            throw hresult_error(E_INVALIDARG,L"Enter an IPv4 address or DNS name, optionally followed by :port.");
        if(colon!=std::wstring::npos) {
            auto port=profile.server.substr(colon+1);
            if(port.empty() || port.size()>5 || port.find_first_not_of(L"0123456789")!=std::wstring::npos ||
               std::stoi(port)<1 || std::stoi(port)>65535)
                throw hresult_error(E_INVALIDARG,L"Server port must be 1–65535.");
        }
        args+=L" +connect "+profile.server;
    }
    return args;
}
}
