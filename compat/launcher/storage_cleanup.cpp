/**
 * Узкая очистка временных записей profile_store и frame_pair.
 * Обходит только ожидаемые уровни каталогов и исключает точки повторной обработки.
 */
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <regex>
#include "storage_cleanup.hpp"

namespace fs=std::filesystem;
namespace {
bool regularPath(const fs::path& path) {
    const auto attr=GetFileAttributesW(path.c_str());
    return attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}
bool old(const fs::directory_entry& item) {
    return item.last_write_time()<fs::file_time_type::clock::now()-std::chrono::hours(24);
}
}

unsigned rse::clearTemporaryFiles(const fs::path& data) {
    for(auto folder=data;!folder.empty() && folder!=folder.root_path();folder=folder.parent_path())
        if(!regularPath(folder)) return 0;
    const std::wstring stamp=LR"(\d{4}-\d{2}-\d{2} \d{2}-\d{2}-\d{2}-\d{3})";
    const std::wregex temp(LR"(\.rse-)"+stamp+LR"( UTC \d+-\d{8}\.tmp)");
    const std::wregex pending(stamp+LR"(\.pending)");
    unsigned count=0;
    for(const auto& dir:{data,data/L"profile-backups"}) {
        if(!regularPath(dir)) continue;
        for(const auto& file:fs::directory_iterator(dir)) {
            if(!std::regex_match(file.path().filename().wstring(),temp) || !regularPath(file.path())) continue;
            if(file.is_regular_file() && old(file) && fs::hard_link_count(file)==1 && fs::remove(file)) ++count;
        }
    }
    const auto shots=data/L"screenshots";
    if(!regularPath(shots)) return count;
    for(const auto& game:fs::directory_iterator(shots)) {
        if(!regularPath(game) || !game.is_directory()) continue;
        for(const auto& dir:fs::directory_iterator(game)) {
            if(!std::regex_match(dir.path().filename().wstring(),pending) ||
               !regularPath(dir) || !dir.is_directory() || !old(dir)) continue;
            // Даже неопубликованная пара может быть единственной копией кадра.
            if(fs::exists(dir.path()/L"before.png") && fs::exists(dir.path()/L"after.png")) continue;
            bool safe=true;
            for(const auto& part:fs::directory_iterator(dir)) {
                auto name=part.path().filename();
                if((name!=L"before.png" && name!=L"after.png" && name!=L"settings.txt") ||
                   !regularPath(part) || !part.is_regular_file() || !old(part) || fs::hard_link_count(part)!=1)
                    safe=false;
            }
            if(!safe) continue;
            for(auto name:{L"before.png",L"after.png",L"settings.txt"})
                if(fs::remove(dir.path()/name)) ++count;
            fs::remove(dir);
        }
    }
    return count;
}
