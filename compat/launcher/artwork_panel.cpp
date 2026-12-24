/**
 * Поиск оформления для открытой карточки. Сетевые задачи владеют только
 * копиями запросов, при выборе другой игры их результаты отбрасываются.
 */
#define NOMINMAX
#include "gog_art.hpp"
#include <windows.h>
#undef GetCurrentTime
#include <shlwapi.h>
#include <shcore.h>
#include <thread>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "dashboard.hpp"
#include "profile_archive.hpp"
#include "steam_import.hpp"
#include "localization.hpp"
#pragma comment(lib,"shlwapi.lib")
#pragma comment(lib,"shcore.lib")

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
using namespace rse::art;
using rse::i18n::label;

namespace {
struct SearchState {
    std::wstring key;
    std::vector<Match> rows;
    Pictures pictures;
    std::future<std::vector<Match>> lookup;
    std::future<Pictures> download;
    bool searched{};
};

template<class F> auto background(F work) {
    std::packaged_task<decltype(work())()> job([work]{
        init_apartment();
        struct Apartment { ~Apartment(){uninit_apartment();} } apartment;
        return work();
    });
    auto result=job.get_future();
    std::thread(std::move(job)).detach();
    return result;
}

void preview(Image image,const rse::mesh::Bytes& data) {
    image.Source(nullptr);
    if(data.empty())return;
    com_ptr<IStream> stream;
    stream.attach(SHCreateMemStream(data.data(),UINT(data.size())));
    if(!stream)throw std::bad_alloc();
    Windows::Storage::Streams::IRandomAccessStream source{nullptr};
    check_hresult(CreateRandomAccessStreamOverStream(stream.get(),BSOS_DEFAULT,guid_of<decltype(source)>(),put_abi(source)));
    Media::Imaging::BitmapImage bitmap;
    bitmap.DecodePixelHeight(160);
    bitmap.SetSource(source);
    image.Source(bitmap);
}
}

void Dashboard::setupArtworkSearch() {
    struct GogQueue {
        std::future<bool> work;
        std::map<std::pair<unsigned,bool>,std::chrono::steady_clock::time_point> retry;
        unsigned active{};
    };
    auto queue=std::make_shared<GogQueue>();
    timer.Tick([this,queue](auto&&,auto&&){
        using Clock=std::chrono::steady_clock;
        if(queue->work.valid()) {
            if(queue->work.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            try {
                if(!queue->work.get())OutputDebugStringW(L"RSE: incomplete GOG artwork.\n");
            } catch(const std::exception&) {OutputDebugStringW(L"RSE: GOG cache unavailable.\n");}
              catch(const hresult_error&) {OutputDebugStringW(L"RSE: GOG catalog unavailable.\n");}
            filterGames();
            if(selected<library.games.size() && library.games[selected].gogId==queue->active) {
                showArtwork();
                describeGame();
            }
        }
        auto start=[&](unsigned id) {
            if(!id)return false;
            auto& next=queue->retry[{id,library.showCovers}];
            if(next>Clock::now())return false;
            next=Clock::now()+std::chrono::minutes(15);
            queue->active=id;
            std::packaged_task<bool()> task([id,base=library.base,lang=rse::i18n::languageCode(),images=library.showCovers]{
                return rse::gog::fetch(base,id,lang,images);
            });
            queue->work=task.get_future();
            std::thread(std::move(task)).detach();
            return true;
        };
        if(selected<library.games.size() && start(library.games[selected].gogId))return;
        for(const auto& game:library.games)if(start(game.gogId))break;
    });
    auto imports=std::make_shared<SteamImport>();
    timer.Tick([this,imports](auto&&,auto&&){
        try {
            auto id=imports->poll(library,selected);
            if(!id)return;
            filterGames();
            if(selected<library.games.size() && library.games[selected].steamId==id)showArtwork();
        } catch(...) {
            OutputDebugStringW(L"Steam artwork import failed. Will retry later.\n");
        }
    });
    auto state=std::make_shared<SearchState>();
    auto query=root.FindName(L"ArtQuery").as<TextBox>();
    auto list=root.FindName(L"ArtResults").as<ComboBox>();
    auto status=root.FindName(L"ArtStatus").as<TextBlock>();
    auto panel=root.FindName(L"ArtPreview").as<Grid>();
    auto apply=root.FindName(L"ArtApply").as<Button>();
    auto group=root.FindName(L"ProfileGroup").as<Expander>();
    auto key=[this] {
        return library.comparisons(selected).wstring()+L"|"+library.games.at(selected).name;
    };
    auto hide=[panel,apply] {
        panel.Visibility(Visibility::Collapsed);
        apply.Visibility(Visibility::Collapsed);
    };
    auto search=[state,query,list,status,hide] {
        std::wstring title(query.Text());
        if(title.find_first_not_of(L" \t")==std::wstring::npos)return;
        state->searched=true;
        state->download={};
        hide();
        list.Items().Clear();
        list.Visibility(Visibility::Collapsed);
        status.Text(label(L"Searching Steam…"));
        state->lookup=background([title]{return rse::art::search(title);});
    };
    root.FindName(L"ArtSearch").as<Button>().Click([search](auto&&,auto&&){search();});
    list.SelectionChanged([=](auto&&,auto&&) {
        auto i=size_t(list.SelectedIndex());
        if(i>=state->rows.size())return;
        hide();
        status.Text(label(L"Searching Steam…"));
        state->download=background([id=state->rows[i].id]{return download(id);});
    });
    auto save=[this,state,status,key,hide] {
        if(selected>=library.games.size() || state->key!=key())return;
        auto& game=library.games[selected];
        auto cover=game.coverFile,banner=game.bannerFile;
        try {
            auto dir=library.base/L"user-data/compat/artwork";
            auto& pair=state->pictures;
            if(!pair.cover.empty())
                game.coverFile=rse::profiles::install(dir,pair.cover);
            if(!pair.banner.empty())
                game.bannerFile=rse::profiles::install(dir,pair.banner);
            library.save();
        } catch(...) {
            game.coverFile.swap(cover);
            game.bannerFile.swap(banner);
            status.Text(label(L"Cannot save profile."));
            return;
        }
        hide();
        filterGames();
        showArtwork();
        status.Text(label(L"Artwork saved."));
    };
    apply.Click([save](auto&&,auto&&){save();});
    timer.Tick([=,this](auto&&,auto&&) {
        if(selected>=library.games.size() || !root.FindName(L"Profile").as<StackPanel>().IsLoaded())return;
        auto& game=library.games[selected];
        auto ready=[](auto& task){return task.valid() && task.wait_for(std::chrono::seconds(0))==std::future_status::ready;};
        try {
            if(state->key!=key()) {
                *state=SearchState{};
                state->key=key();
                hide();
                list.Items().Clear();
                list.Visibility(Visibility::Collapsed);
                query.Text(game.name);
                status.Text(label(L"Select a title to preview its artwork."));
            }
            if(!game.steamId && group.IsExpanded() && !state->searched && library.showCovers &&
               (game.coverFile.empty() || game.bannerFile.empty()))search();
            if(ready(state->lookup)) {
                state->rows=state->lookup.get();
                if(state->rows.empty()){status.Text(label(L"No matching artwork."));return;}
                for(auto& item:state->rows)list.Items().Append(box_value(hstring(item.title+L" · "+std::to_wstring(item.id))));
                list.Visibility(Visibility::Visible);
                list.SelectedIndex(0);
            }
            if(!ready(state->download))return;
            auto& pair=state->pictures;
            pair=state->download.get();
            if(pair.cover.empty() && pair.banner.empty()){status.Text(label(L"No matching artwork."));return;}
            preview(root.FindName(L"ArtPoster").as<Image>(),pair.cover);
            preview(root.FindName(L"ArtHero").as<Image>(),pair.banner);
            panel.Visibility(Visibility::Visible);
            apply.Visibility(Visibility::Visible);
            status.Text(label(L"Select a title to preview its artwork."));
        } catch(...) {
            hide();
            status.Text(label(L"Steam artwork unavailable. Try again."));
        }
    });
}
