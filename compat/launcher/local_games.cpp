/**
 * Локальные игры без встроенных адаптеров RSE. Библиотека хранит ссылки на
 * EXE и настройки фильтра. Удаление записи не затрагивает каталог игры.
 */
#define NOMINMAX
#include "gog_art.hpp"
#include "library.hpp"
#include "steam_library.hpp"
#include "preparation.hpp"
#include <algorithm>
#include <winrt/base.h>

namespace fs=std::filesystem;

namespace {
std::wstring galleryKey(const fs::path& path,const std::vector<Game>& games) {
    // Имена, созданные старыми версиями, вычислялись по FNV-1a.
    unsigned long long hash=14695981039346656037ULL;
    for(auto ch:path.native()) hash=(hash^towlower(ch))*1099511628211ULL;
    for(;;++hash) {
        auto key=std::to_wstring(hash);
        if(std::none_of(games.begin(),games.end(),[&](const auto& g){return g.galleryId==key;}))
            return key;
    }
}

fs::path localPath(const fs::path& path,bool steam) {
    if(!path.is_absolute() || path.root_name().native().size()!=2 ||
       (!steam && _wcsicmp(path.extension().c_str(),L".exe")) ||
       path.native().find(L':',2)!=std::wstring::npos || path.native().find(L'\0')!=std::wstring::npos)
        throw winrt::hresult_invalid_argument(L"Choose a local Windows executable.");
    return path.lexically_normal();
}
}

bool GameLibrary::installed(unsigned index) const {
    const auto& g=games.at(index);
    std::error_code ec;
    if(g.steamId) return fs::is_directory(g.executable,ec);
    const auto path=g.external()?g.executable:base/L"user-data/compat"/g.id/rse::preparedExecutable(g.id);
    return fs::is_regular_file(path,ec);
}

void GameLibrary::relocate(unsigned index,const fs::path& path,const fs::path& steamRoot) {
    if(index>=games.size() || !games[index].external() || running())
        throw winrt::hresult_invalid_argument(L"Close the game before changing its location.");
    auto& game=games[index];
    fs::path next;
    if(game.steamId) {
        for(const auto& entry:rse::steam::installed(steamRoot))
            if(entry.appId==game.steamId) {next=entry.folder;break;}
        if(next.empty()) throw winrt::hresult_error(E_FAIL,L"Steam has no completed installation for this game.");
    } else next=localPath(path,false);
    std::error_code ec;
    if(!(game.steamId?fs::is_directory(next,ec):fs::is_regular_file(next,ec)))
        throw winrt::hresult_invalid_argument(L"The new location is unavailable.");
    if(!game.steamId) for(const auto& other:games) {
        if(&other==&game || !other.external() || other.steamId) continue;
        if(!_wcsicmp(other.executable.c_str(),next.c_str()) || fs::equivalent(other.executable,next,ec))
            throw winrt::hresult_invalid_argument(L"This executable already belongs to another profile.");
    }
    if(game.executable==next) return;
    game.executable.swap(next);
    try { save(); }
    catch(...) { game.executable.swap(next); throw; }
}

unsigned GameLibrary::addGame(const fs::path& path,bool restoring,unsigned steamId) {
    // При загрузке не опрашиваем отключённые диски. Путь проверяется снова при старте.
    auto exe=localPath(path,steamId!=0);
    std::error_code ec;
    if(!restoring && !(steamId?fs::is_directory(exe,ec):fs::is_regular_file(exe,ec)))
        throw winrt::hresult_invalid_argument(L"The executable is unavailable.");
    unsigned count=0;
    for(unsigned i=0;i<games.size();++i) {
        if(!games[i].external()) continue;
        if(steamId && games[i].steamId==steamId) return i;
        if(!steamId && !games[i].steamId && !_wcsicmp(games[i].executable.c_str(),exe.c_str())) return i;
        ++count;
    }
    Game game{L"local-"+std::to_wstring(count+1),exe.stem().wstring(),L"Windows · Local game",L""};
    game.executable=exe;
    game.steamId=steamId;
    if(!steamId) game.galleryId=galleryKey(exe,games);
    if(steamId) {
        game.api=L"Steam · App "+std::to_wstring(steamId);
    }
    if(steamId==10 || steamId==70) game.defaultFps=game.fps=100;
    game.trace=false;
    game.layout().modern=false;
    games.push_back(std::move(game));
    return static_cast<unsigned>(games.size()-1);
}

void GameLibrary::removeGame(unsigned index) {
    if(index>=games.size() || !games[index].external() || running())
        throw winrt::hresult_invalid_argument(L"Cannot remove this profile during a game.");
    auto previous=games;
    auto previousSelection=lastGame;
    if(lastGame==games[index].selectionKey()) lastGame.clear();
    games.erase(games.begin()+index);
    unsigned count=0;
    for(auto& game:games)
        if(game.external()) game.id=L"local-"+std::to_wstring(++count);
    try { save(); }
    catch(...) { games.swap(previous); lastGame.swap(previousSelection); throw; }
}

fs::path GameLibrary::artwork(unsigned index,bool banner) const {
    const auto& game=games.at(index);
    auto& name=banner?game.bannerFile:game.coverFile;
    if(!name.empty()) {
        auto local=base/L"user-data/compat/artwork"/name;
        std::error_code missing;
        if(fs::is_regular_file(local,missing))return local;
    }
    if(game.gogId) {
        auto dir=rse::gog::cache(base,game.gogId);
        std::error_code ec;
        auto path=dir/(banner?L"banner.jpg":L"cover.jpg");
        if(fs::is_regular_file(path,ec))return path;
        if(banner && fs::is_regular_file(dir/L"0.jpg",ec))return dir/L"0.jpg";
    }
    if(game.steamId) {
        auto steam=rse::steam::artwork(game.steamId,banner);
        if(!steam.empty())return steam;
    }
    if(banner)return {};
    auto preview=comparisons(index)/L"Gameplay 01/before.png";
    std::error_code error;
    if(fs::is_regular_file(preview,error)) return preview;
    const auto& original=game.image;
    if(original.empty()) return {};
    const auto path=base/original;
    return fs::is_regular_file(path,error)?path:fs::path{};
}

fs::path GameLibrary::comparisons(unsigned index) const {
    auto& game=games.at(index);
    auto root=base/L"user-data/compat/screenshots";
    if(game.steamId) return root/(L"steam-"+std::to_wstring(game.steamId));
    if(!game.external()) return root/game.id;
    return root/(L"local-"+game.galleryId);
}
