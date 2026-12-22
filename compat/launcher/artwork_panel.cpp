/**
 * Поиск оформления для открытой карточки. Сетевые задачи владеют только
 * копиями запросов, при выборе другой игры их результаты отбрасываются.
 */
#define NOMINMAX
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
#include "steam_art.hpp"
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
    bool automatic{},searched{};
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
        state->automatic=false;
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
        state->automatic=false;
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
            if(!pair.cover.empty() && (!state->automatic || library.artwork(selected).empty()))
                game.coverFile=rse::profiles::install(dir,pair.cover);
            if(!pair.banner.empty() && (!state->automatic || library.artwork(selected,true).empty()))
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
                auto cover=library.artwork(selected).empty(),banner=library.artwork(selected,true).empty();
                if(game.steamId && library.showCovers && (cover || banner)) {
                    state->automatic=true;
                    status.Text(label(L"Searching Steam…"));
                    state->download=background([id=game.steamId,cover,banner]{return download(id,cover,banner);});
                }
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
            if(state->automatic){save();return;}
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
