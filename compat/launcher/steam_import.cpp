/**
 * Сверяет профиль с локальным кэшем Steam и запрашивает отсутствующие
 * картинки по AppID. Результат привязывается к игре даже после смены карточки.
 */
#define NOMINMAX
#include "steam_import.hpp"
#include "library.hpp"
#include "steam_library.hpp"
#include "profile_archive.hpp"
#include <winrt/base.h>
#include <thread>
#include <algorithm>

namespace rse::art {
namespace fs=std::filesystem;
namespace {
mesh::Bytes readImage(const fs::path& file) {
    if(file.empty())return {};
    try {return profiles::image(file);}
    catch(...) {
        OutputDebugStringW(L"Unreadable Steam image. Trying an alternate source.\n");
        return {};
    }
}

Pictures collect(unsigned id,const fs::path& root,const std::wstring& cover,const std::wstring& banner) {
    winrt::init_apartment();
    struct Apartment { ~Apartment(){winrt::uninit_apartment();} } apartment;
    const auto cached=steam::cachedArt(id);
    const bool wantCover=cover.empty() || readImage(root/cover).empty();
    const bool wantBanner=banner.empty() || readImage(root/banner).empty();
    const bool wantIcon=readImage(profiles::iconPath(root,id)).empty();
    Pictures art;
    if(wantCover)art.cover=readImage(cached.cover);
    if(wantBanner)art.banner=readImage(cached.hero);
    if(wantIcon)art.icon=readImage(cached.icon);
    const bool missingCover=wantCover && art.cover.empty();
    const bool missingBanner=wantBanner && art.banner.empty();
    const bool missingIcon=wantIcon && art.icon.empty();
    if(missingCover || missingBanner || missingIcon) {
        auto remote=download(id,missingCover,missingBanner,missingIcon);
        if(missingCover)art.cover=std::move(remote.cover);
        if(missingBanner)art.banner=remote.banner.empty()?readImage(cached.header):std::move(remote.banner);
        if(missingIcon)art.icon=std::move(remote.icon);
    }
    // Для старых изданий в каталоге бывает только горизонтальная капсула.
    if(wantCover && art.cover.empty())art.cover=readImage(cached.header);
    return art;
}
}

bool SteamImport::commit(GameLibrary& library) {
    auto art=pending.get();
    auto it=std::find_if(library.games.begin(),library.games.end(),
        [this](const Game& game){return game.steamId==active;});
    if(it==library.games.end() || !library.showCovers)return false;
    const auto root=library.base/L"user-data/compat/artwork";
    auto cover=it->coverFile,banner=it->bannerFile;
    if(!art.icon.empty())profiles::storeIcon(root,active,art.icon);
    if(art.cover.empty() && art.banner.empty())return !art.icon.empty();
    try {
        if(!art.cover.empty())it->coverFile=profiles::install(root,art.cover);
        if(!art.banner.empty())it->bannerFile=profiles::install(root,art.banner);
        library.save();
    } catch(...) {
        it->coverFile.swap(cover);
        it->bannerFile.swap(banner);
        throw;
    }
    return true;
}

unsigned SteamImport::poll(GameLibrary& library,unsigned selected) {
    unsigned changed{};
    if(pending.valid()) {
        if(pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return 0;
        if(commit(library))changed=active;
    }
    if(!library.showCovers)return changed;
    const auto now=Clock::now();
    auto start=[&](const Game& game) {
        const auto id=game.steamId;
        if(!id || retry[id]>now)return false;
        retry[id]=now+std::chrono::minutes(15);
        active=id;
        std::packaged_task<Pictures()> task([id,root=library.base/L"user-data/compat/artwork",
                                            cover=game.coverFile,banner=game.bannerFile]{
            return collect(id,root,cover,banner);
        });
        pending=task.get_future();
        std::thread(std::move(task)).detach();
        return true;
    };
    if(selected<library.games.size() && start(library.games[selected]))return changed;
    for(const auto& game:library.games)if(start(game))break;
    return changed;
}
}
