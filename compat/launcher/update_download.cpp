/**
 * Загрузка официальных релизов через WinHTTP и запуск Inno Setup.
 * URL фиксированы, режим установки зависит от регистрации текущей копии.
 */
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <shlobj.h>
#include <memory>
#include <fstream>
#include <vector>
#include "updates.hpp"
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"ole32.lib")

namespace fs=std::filesystem;
namespace rse::updates {
namespace {
using Http=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
using File=std::unique_ptr<void,decltype(&CloseHandle)>;

void ensure(bool ok) {
    if(!ok)throw std::runtime_error("RSE update failed");
}

std::string fetch(const std::wstring& path,unsigned limit) {
    Http session(WinHttpOpen(L"RSE Update",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),WinHttpCloseHandle);
    ensure(session && WinHttpSetTimeouts(session.get(),8000,10000,15000,30000));
    Http connection(WinHttpConnect(session.get(),L"github.com",INTERNET_DEFAULT_HTTPS_PORT,0),WinHttpCloseHandle);
    ensure(bool(connection));
    const auto target=L"/andqaz/retro-seamless-engine/releases/"+path;
    Http request(WinHttpOpenRequest(connection.get(),L"GET",target.c_str(),nullptr,nullptr,nullptr,
        WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH),WinHttpCloseHandle);
    ensure(bool(request));
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    ensure(WinHttpSetOption(request.get(),WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy))!=0);
    ensure(WinHttpSendRequest(request.get(),nullptr,0,nullptr,0,0,0) && WinHttpReceiveResponse(request.get(),nullptr));
    DWORD code{},size=sizeof(code);
    ensure(WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        nullptr,&code,&size,nullptr) && code==200);
    std::string data;
    data.reserve(limit);
    std::vector<char> buffer(65536);
    DWORD count{};
    do {
        ensure(WinHttpReadData(request.get(),buffer.data(),DWORD(buffer.size()),&count) && data.size()+count<=limit);
        data.append(buffer.data(),count);
    } while(count);
    return data;
}

fs::path cache() {
    PWSTR raw{};
    ensure(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)));
    fs::path folder(raw);
    CoTaskMemFree(raw);
    return folder/L"RSE"/L"Updates";
}

bool registered(const fs::path& folder) {
    wchar_t location[32768]{};
    DWORD bytes=sizeof(location);
    constexpr auto key=LR"(Software\Microsoft\Windows\CurrentVersion\Uninstall\{6C85DC70-299A-43B5-92E1-17F261D6543D}_is1)";
    return RegGetValueW(HKEY_CURRENT_USER,key,L"InstallLocation",RRF_RT_REG_SZ,nullptr,location,&bytes)==ERROR_SUCCESS
        && fs::equivalent(folder,location);
}
}

Release check(bool download) {
    auto result=parse(fetch(L"latest/download/RSE-update.txt",512));
    if(!newer(result.version,current))return {};
    if(!download)return result;
    const std::wstring version(result.version.begin(),result.version.end());
    const auto name=L"RSE-"+version+L"-Setup-x64.exe";
    const auto bytes=fetch(L"download/v"+version+L"/"+name,result.size);
    ensure(bytes.size()==result.size && sha256(bytes)==result.digest);
    const auto folder=cache();
    fs::create_directories(folder);
    result.setup=folder/L"RSE-Setup-x64.exe";
    std::ofstream out(result.setup,std::ios::binary|std::ios::trunc);
    out.write(bytes.data(),std::streamsize(bytes.size()));
    out.close();
    ensure(bool(out));
    return result;
}

void install(const Release& release,bool restart) {
    ensure(newer(release.version,current));
    wchar_t module[32768]{};
    const auto n=GetModuleFileNameW(nullptr,module,32768);
    ensure(n && n<32768);
    const auto folder=fs::path(module).parent_path();
    // Держим запрет записи и удаления до создания процесса установщика.
    File file(CreateFileW(release.setup.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr),CloseHandle);
    if(file.get()==INVALID_HANDLE_VALUE) {
        file.release();
        throw std::runtime_error("Missing update");
    }
    LARGE_INTEGER length{};
    ensure(GetFileSizeEx(file.get(),&length) && length.QuadPart==release.size);
    std::string bytes(release.size,'\0');
    DWORD read{};
    ensure(ReadFile(file.get(),bytes.data(),release.size,&read,nullptr) &&
           read==release.size && sha256(bytes)==release.digest);
    auto args=L"\""+release.setup.wstring()+L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /NOCLOSEAPPLICATIONS /DIR=\""+
        folder.wstring()+L"\" /RSEWAIT="+std::to_wstring(GetCurrentProcessId());
    if(!registered(folder))args+=L" /RSEPORTABLE=1";
    if(restart)args+=L" /RSERESTART=1";
    STARTUPINFOW startup{sizeof(STARTUPINFOW)};
    PROCESS_INFORMATION process{};
    ensure(CreateProcessW(release.setup.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,
        release.setup.parent_path().c_str(),&startup,&process)!=0);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}
}
