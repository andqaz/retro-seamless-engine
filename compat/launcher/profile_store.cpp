/**
 * Реализация хранения профилей Win32. Короткая межпроцессная блокировка
 * объединяет проверку версии, резервирование и замену на одном томе.
 */
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>
#include <algorithm>
#include <atomic>
#include "profile_store.hpp"

namespace fs=std::filesystem;
using namespace winrt;
namespace {
constexpr size_t maxSize=16*1024*1024;
constexpr size_t autoLimit=10;

void ensureDirectory(const fs::path& path) {
    std::error_code ec;
    fs::create_directories(path,ec);
    if(ec) throw hresult_error(E_ACCESSDENIED,L"Cannot create the profile folder. Check write access.");
}

std::optional<std::string> readBytes(const fs::path& path) {
    file_handle input(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                             nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!input) {
        const auto error=GetLastError();
        if(error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND) return {};
        throw hresult_error(HRESULT_FROM_WIN32(error),L"Cannot read the profile file.");
    }
    LARGE_INTEGER size{};
    check_bool(GetFileSizeEx(input.get(),&size));
    if(size.QuadPart>static_cast<LONGLONG>(maxSize))
        throw hresult_error(E_FAIL,L"Profile file is larger than 16 MiB.");
    std::string bytes(static_cast<size_t>(size.QuadPart),'\0');
    DWORD count{};
    check_bool(ReadFile(input.get(),bytes.data(),DWORD(bytes.size()),&count,nullptr));
    if(count!=bytes.size()) throw hresult_error(E_FAIL,L"Incomplete profile read.");
    return bytes;
}

std::wstring stamp() {
    static std::atomic<unsigned> sequence{};
    SYSTEMTIME t{};
    GetSystemTime(&t);
    wchar_t text[80]{};
    swprintf_s(text,L"%04u-%02u-%02u %02u-%02u-%02u-%03u UTC %lu-%08u",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,
        GetCurrentProcessId(),sequence++);
    return text;
}

void publish(const fs::path& path,const std::string& bytes,bool replace) {
    if(bytes.size()>maxSize) throw hresult_error(E_FAIL,L"Profile exceeds 16 MiB.");
    auto temp=path.parent_path()/(L".rse-"+stamp()+L".tmp");
    file_handle output(CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(!output) throw_last_error();
    try {
        DWORD count{};
        check_bool(WriteFile(output.get(),bytes.data(),DWORD(bytes.size()),&count,nullptr));
        if(count!=bytes.size()) throw hresult_error(E_FAIL,L"Incomplete profile write.");
        check_bool(FlushFileBuffers(output.get()));
        output.close();
        check_bool(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH |
                               (replace?MOVEFILE_REPLACE_EXISTING:0)));
    } catch(...) {
        output.close();
        DeleteFileW(temp.c_str());
        throw;
    }
}

file_handle acquire(const fs::path& file,const std::optional<std::string>& previous,bool readable) {
    if(!readable) throw hresult_error(E_ACCESSDENIED,L"Profiles are read-only. Reopen RSE after checking the data folder.");
    ensureDirectory(file.parent_path());
    file_handle lock(CreateFileW((file.parent_path()/L"settings.lock").c_str(),GENERIC_WRITE|DELETE,
                            0,nullptr,OPEN_ALWAYS,FILE_FLAG_DELETE_ON_CLOSE,nullptr));
    if(!lock) throw hresult_error(HRESULT_FROM_WIN32(GetLastError()),L"Cannot lock profiles. Check access or retry.");
    if(readBytes(file)!=previous)
        throw hresult_error(E_CHANGED_STATE,L"Another session changed your profiles. Reopen RSE to load them.");
    return lock;
}

void snapshot(const fs::path& file,const std::string& bytes,const wchar_t* category) {
    const auto folder=file.parent_path()/L"profile-backups";
    ensureDirectory(folder);
    publish(folder/(stamp()+L" "+category+L".json"),bytes,false);
}
}

namespace rse {
ProfileStore::ProfileStore(const fs::path& root):file(root/L"user-data/compat/settings.json") {}

const std::optional<std::string>& ProfileStore::open() {
    readable=false;
    previous=readBytes(file);
    readable=true;
    return previous;
}

std::vector<std::wstring> ProfileStore::list() const {
    std::vector<std::wstring> names;
    std::error_code ec;
    fs::directory_iterator it(file.parent_path()/L"profile-backups",ec);
    if(ec==std::errc::no_such_file_or_directory) return names;
    for(;!ec && it!=fs::directory_iterator{};it.increment(ec)) {
        auto name=it->path().filename().wstring();
        if(name.ends_with(L".json") && !name.ends_with(L" damaged.json") && it->is_regular_file(ec))
            names.push_back(std::move(name));
    }
    if(ec) throw hresult_error(E_FAIL,L"Cannot list profile backups.");
    std::sort(names.rbegin(),names.rend());
    return names;
}

std::string ProfileStore::readBackup(const std::wstring& name) const {
    if(name.empty() || name.find_first_of(L"\\/:")!=std::wstring::npos ||
       name.find(L'\0')!=std::wstring::npos || !name.ends_with(L".json"))
        throw hresult_invalid_argument(L"Invalid backup name.");
    auto bytes=readBytes(file.parent_path()/L"profile-backups"/name);
    if(!bytes) throw hresult_error(E_FAIL,L"The selected backup is unavailable.");
    return std::move(*bytes);
}

void ProfileStore::backup(const std::string& bytes) const {
    auto lock=acquire(file,previous,readable);
    snapshot(file,bytes,L"manual");
}

void ProfileStore::commit(std::string bytes,const wchar_t* category) const {
    auto lock=acquire(file,previous,readable);
    if(previous==bytes) return;
    if(previous) snapshot(file,*previous,category);
    else snapshot(file,bytes,L"auto");
    publish(file,bytes,true);
    previous=std::move(bytes);
    // Сбой ротации уже не должен превращать успешное сохранение в ошибку.
    try {
        size_t count=0;
        for(const auto& name:list()) {
            if(!name.ends_with(L" auto.json") || ++count<=autoLimit) continue;
            const auto path=file.parent_path()/L"profile-backups"/name;
            if(!DeleteFileW(path.c_str())) OutputDebugStringW(L"RSE: cannot rotate profile backup.\n");
        }
    } catch(const hresult_error&) { OutputDebugStringW(L"RSE: backup rotation unavailable.\n"); }
}
}
