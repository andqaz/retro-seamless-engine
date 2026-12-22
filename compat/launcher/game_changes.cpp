/**
 * Транзакции запуска RSE. Перед записью создаёт резервные копии, затем
 * публикует журнал с SHA-256 исходных и новых данных. Откат повторяем после сбоя.
 */
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <fstream>
#include <sstream>
#include "game_changes.hpp"
#pragma comment(lib,"bcrypt.lib")

using namespace winrt;
namespace fs=std::filesystem;
namespace {
constexpr auto absent="-";
constexpr auto indexFile=L"changes.tsv";
void fail(const wchar_t* text) { throw hresult_error(E_FAIL,hstring(text)); }

void checkPath(fs::path path) {
    while(!path.empty() && path!=path.root_path()) {
        auto attrs=GetFileAttributesW(path.c_str());
        if(attrs!=INVALID_FILE_ATTRIBUTES && (attrs&FILE_ATTRIBUTE_REPARSE_POINT))
            fail(L"Game changes cannot follow linked folders or files.");
        path=path.parent_path();
    }
}

file_handle lockFolder(const fs::path& folder) {
    checkPath(folder);
    fs::create_directories(folder);
    file_handle lock(CreateFileW((folder/L"changes.lock").c_str(),GENERIC_WRITE|DELETE,0,nullptr,
                                OPEN_ALWAYS,FILE_FLAG_DELETE_ON_CLOSE,nullptr));
    if(!lock) fail(L"Game files are busy or the journal is not writable.");
    return lock;
}

std::string digest(const fs::path& path) {
    checkPath(path);
    if(!fs::exists(path)) return absent;
    if(!fs::is_regular_file(path) || fs::hard_link_count(path)>1 || fs::file_size(path)>64*1024*1024)
        fail(L"Unsupported game configuration file or hard link.");
    std::ifstream input(path,std::ios::binary);
    if(!input) fail(L"Cannot read a game file.");
    std::vector<unsigned char> bytes(static_cast<size_t>(fs::file_size(path)));
    if(!input.read(reinterpret_cast<char*>(bytes.data()),bytes.size()) || input.peek()!=EOF)
        fail(L"Game file changed while reading.");
    unsigned char hash[32]{};
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,bytes.data(),ULONG(bytes.size()),hash,sizeof(hash))<0)
        fail(L"Cannot verify game files.");
    constexpr char hex[]="0123456789abcdef";
    std::string result;
    for(auto byte:hash) {result+=hex[byte>>4]; result+=hex[byte&15];}
    return result;
}

std::wstring versionName() {
    FILETIME time{};
    GetSystemTimePreciseAsFileTime(&time);
    SYSTEMTIME t{};
    check_bool(FileTimeToSystemTime(&time,&t));
    wchar_t name[64]{};
    swprintf_s(name,L"%04u-%02u-%02u %02u-%02u-%02u-%03u UTC-%08x",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,time.dwLowDateTime);
    return name;
}

fs::path original(const fs::path& folder,size_t i) {return folder/(std::to_wstring(i)+L".original");}

void rollbackFile(const fs::path& path,const fs::path& saved,const std::string& before,const std::string& after) {
    auto current=digest(path);
    if(current==before) return;
    if(current!=after) fail(L"Game files have changed. Your edits were preserved.");
    if(before==absent) {
        check_bool(DeleteFileW(path.c_str()));
        return;
    }
    auto temp=path.parent_path()/(L".rse-restore-"+versionName()+L".tmp");
    fs::copy_file(saved,temp);
    try {
        if(digest(temp)!=before || digest(path)!=after) fail(L"Restore stopped because a file changed.");
        check_bool(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH));
    } catch(...) {DeleteFileW(temp.c_str()); throw;}
}

// Удаляем только собственные файлы незавершённого снимка.
void discard(const fs::path& stage,size_t count) {
    for(size_t i=0;i<count;++i) fs::remove(original(stage,i));
    fs::remove(stage/indexFile);
    fs::remove(stage);
}
}

namespace rse {
GameChanges::GameChanges(const Path& data,const std::wstring& id)
    :folder(data/L"game-changes"/id),targets(gameTargets(data,id)) {
    if(targets.empty()) return;
    guard=lockFolder(folder);
    stage=folder/(versionName()+L".pending");
    if(!fs::create_directory(stage)) fail(L"Cannot reserve a game snapshot.");
    try {
        for(size_t i=0;i<targets.size();++i) {
            const auto& path=targets[i];
            auto hash=digest(path);
            if(hash==absent) continue;
            fs::copy_file(path,original(stage,i));
            if(digest(original(stage,i))!=hash) fail(L"Cannot verify the original game file.");
        }
        preparing=true;
    } catch(...) {discard(stage,targets.size()); throw;}
}

GameChanges::~GameChanges() {
    if(!preparing) return;
    try {
        for(size_t i=0;i<targets.size();++i) {
            auto copy=original(stage,i);
            rollbackFile(targets[i],copy,digest(copy),digest(targets[i]));
        }
        discard(stage,targets.size());
    } catch(...) {OutputDebugStringW(L"RSE: incomplete launch snapshot retained for recovery.\n");}
}

void GameChanges::commit() {
    if(!preparing) return;
    std::ofstream log(stage/indexFile,std::ios::binary);
    std::vector<bool> changed(targets.size());
    bool publish=false;
    for(size_t i=0;i<targets.size();++i) {
        auto before=digest(original(stage,i)),after=digest(targets[i]);
        if(before==after) continue;
        changed[i]=publish=true;
        log<<i<<'\t'<<before<<'\t'<<after<<'\t'<<to_string(targets[i].filename().wstring())<<"\n";
    }
    log.close();
    if(!log) fail(L"Cannot write the game change journal.");
    if(publish) {
        auto published=stage;
        published.replace_extension();
        fs::rename(stage,published);
        preparing=false;
        // Оригиналы неизменённых файлов не нужны после успешной публикации.
        for(size_t j=0;j<changed.size();++j)
            if(!changed[j]) {std::error_code ec;fs::remove(original(published,j),ec);}
    } else {
        preparing=false;
        discard(stage,targets.size());
    }
}

std::vector<std::wstring> GameChanges::history(const Path& data,const std::wstring& id) {
    std::vector<std::wstring> names;
    const auto folder=data/L"game-changes"/id;
    checkPath(folder);
    if(!fs::exists(folder)) return names;
    for(const auto& entry:fs::directory_iterator(folder)) {
        const auto path=entry.path();
        if(path.has_extension() || !entry.is_directory()) continue;
        checkPath(path);
        if(fs::is_regular_file(path/indexFile)) names.push_back(path.filename().wstring());
    }
    std::sort(names.rbegin(),names.rend());
    return names;
}

unsigned GameChanges::undo(const Path& data,const std::wstring& id,const std::wstring& version) {
    auto files=gameTargets(data,id);
    if(files.empty()) fail(L"No prepared game selected.");
    auto root=data/L"game-changes"/id;
    auto lock=lockFolder(root);
    auto entries=history(data,id);
    if(entries.empty() || entries.front()!=version) fail(L"The journal changed. Refresh it and try again.");
    const auto dir=root/version;
    struct Record {size_t index; std::string before,after;};
    std::vector<Record> plan;
    std::ifstream log(dir/indexFile);
    for(std::string line;std::getline(log,line);) {
        std::istringstream stream(line);
        Record item{};
        std::string name;
        if(!(stream>>item.index>>item.before>>item.after) || stream.get()!='\t' ||
           !std::getline(stream,name) || item.index>=files.size() ||
           (!plan.empty() && item.index<=plan.back().index) ||
           name!=to_string(files[item.index].filename().wstring()) ||
           digest(original(dir,item.index))!=item.before)
            fail(L"Game backup is incomplete or damaged.");
        const auto current=digest(files[item.index]);
        if(current!=item.before && current!=item.after)
            throw hresult_error(E_CHANGED_STATE,hstring(L"Changed outside RSE. Kept "+files[item.index].filename().wstring()));
        plan.push_back(item);
    }
    if(!log.eof() || plan.empty()) fail(L"Invalid game journal.");
    log.close();
    for(const auto& item:plan)
        rollbackFile(files[item.index],original(dir,item.index),item.before,item.after);
    fs::rename(dir,dir.wstring()+L".restored");
    return unsigned(plan.size());
}
}
