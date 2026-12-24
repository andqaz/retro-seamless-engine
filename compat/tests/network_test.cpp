/**
 * Автономные проверки сети. Используют только адреса собственного ПК
 * и временные конфигурации в каталоге сборки. Не запускают игры.
 */
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>
#include "../launcher/network.hpp"
#include <fstream>
#include <cstdio>
#include <stdexcept>

namespace fs=std::filesystem;
using namespace rse::net;
namespace {
void require(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}
std::string load(const fs::path& file) {
    std::ifstream in(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
void files() {
    auto dir=fs::path(L"network-test-"+std::to_wstring(GetCurrentProcessId()));
    require(fs::create_directory(dir),"directory");
    const auto ini=dir/L"Options.ini";
    std::ofstream(ini)<<"IPAddress = 0.0.0.0\nGameSpyIPAddress = 10.0.0.7\nAudio = 35\n";
    updateFile(ini,true,L"192.0.2.1");
    updateFile(ini,true,L"192.0.2.2");
    require(load(ini)=="IPAddress = 192.0.2.2\r\nGameSpyIPAddress = 192.0.2.2\r\nAudio = 35\r\n","bind");
    std::ofstream(ini,std::ios::app)<<"Video = High\n";
    updateFile(ini,true,L"");
    require(load(ini)=="IPAddress = 0.0.0.0\r\nGameSpyIPAddress = 10.0.0.7\r\nAudio = 35\r\nVideo = High\r\n","restore");
    const std::string bom="\xef\xbb\xbf" "IPAddress = 0.0.0.0\nDetail = 2\n";
    std::ofstream(ini,std::ios::binary)<<bom;
    updateFile(ini,true,L"192.0.2.4");
    updateFile(ini,true,L"");
    require(load(ini)==bom,"UTF-8 restoration");
    fs::remove(ini);
    auto nic=dir/L"nics_test.ini";
    updateFile(nic,false,L"192.0.2.1");
    require(load(nic)=="NIC: 192.0.2.1\r\n","NIC");
    updateFile(nic,false,L"");
    require(!fs::exists(nic) && fs::remove(dir),"cleanup");
}
}
int main() try {
    winrt::init_apartment();
    Profile p;
    require(quakeArgs(p,L"").empty(),"default");
    require(!checkLocal(p,false).empty(),"loopback");
    unsigned passed=0;
    for(auto& item:adapters()) {
        p.adapter=item.id;
        require(resolve(p)==item.ip,"resolve");
        if(!checkLocal(p,false).empty()) ++passed;
    }
    p.adapter=L"missing-adapter";
    bool offline=false;
    try { resolve(p); } catch(const winrt::hresult_error&) { offline=true; }
    require(offline,"offline");
    p.join=true;
    p.server=L"play.example.org:27961";
    require(quakeArgs(p,L"192.0.2.10").ends_with(L"+connect play.example.org:27961"),"join");
    for(auto invalid:{L"",L"1.2.3.999",L"host:0",L"host:65536",L"host:27+quit",L"host;quit",L"host +exec",L"-host",L"foo..com"}) {
        p.server=invalid;
        bool rejected=false;
        try { quakeArgs(p,L""); } catch(const winrt::hresult_error&) { rejected=true; }
        require(rejected,"invalid host");
    }
    files();
    std::printf("UDP round trips: loopback + %u adapters. Direct connect, offline, INI backup and restore passed.\n",passed);
} catch(const winrt::hresult_error& e) {
    std::fprintf(stderr,"%s\n",winrt::to_string(e.message()).c_str());
    return 1;
} catch(const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
