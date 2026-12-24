/**
 * Поиск оформления для открытой карточки. Сетевые задачи владеют только
 * копиями запросов, при выборе другой игры их результаты отбрасываются.
 */
#define NOMINMAX
#include "gog_art.hpp"
#include "catalog_art.hpp"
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
struct ArtSlot {
    ComboBox list{nullptr};
    Image image{nullptr};
    TextBlock hint{nullptr};
    std::wstring title,story;
    rse::mesh::Bytes bytes;
    std::shared_future<Pictures> pending;
    int first{1};
};
struct SearchState {
    std::wstring key;
    std::vector<Match> rows;
    ArtSlot slots[2];
    bool syncing{};
    std::wstring saved[2];
    std::future<std::vector<Match>> lookup;
    std::map<size_t,std::shared_future<Pictures>> requests;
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

void Dashboard::setupArtworkSearch(HWND owner) {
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
    auto status=root.FindName(L"ArtStatus").as<TextBlock>();
    status.RegisterPropertyChangedCallback(TextBlock::TextProperty(),[](auto const& sender,auto const&){
        auto text=sender.template as<TextBlock>();
        text.Visibility(text.Text().empty()?Visibility::Collapsed:Visibility::Visible);
    });
    status.Visibility(Visibility::Collapsed);
    auto apply=root.FindName(L"ArtApply").as<Button>();
    auto story=root.FindName(L"ArtStory").as<CheckBox>();
    auto group=root.FindName(L"TabPage5").as<StackPanel>();
    auto key=[this] {
        return library.comparisons(selected).wstring()+L"|"+library.games.at(selected).name;
    };
    auto current=[this,state,key] {return selected<library.games.size() && state->key==key();};
    auto update=[state,apply,story] {
        auto& cover=state->slots[0];
        auto& banner=state->slots[1];
        bool dirty=!cover.bytes.empty() || !banner.bytes.empty();
        apply.IsEnabled(dirty && !cover.pending.valid() && !banner.pending.valid());
        const auto& text=cover.story.empty()?banner.story:cover.story;
        story.Visibility(text.empty()?Visibility::Collapsed:Visibility::Visible);
        ToolTipService::SetToolTip(story,box_value(hstring(text)));
        if(text.empty())story.IsChecked(false);
    };
    auto restore=[this,state](int index){
        auto& slot=state->slots[index];
        slot.pending={};
        slot.bytes.clear();
        slot.title.clear();
        slot.story.clear();
        slot.image.Source(nullptr);
        auto path=library.artwork(selected,index==1);
        if(!path.empty()){
            Media::Imaging::BitmapImage bitmap;
            bitmap.DecodePixelHeight(240);
            bitmap.UriSource(Windows::Foundation::Uri(L"file:///"+path.generic_wstring()));
            slot.image.Source(bitmap);
        }
        slot.hint.Text(path.empty()?label(L"No image"):L"");
    };
    // Сохраняем подготовленную картинку при повторном поиске по другому названию.
    auto populate=[state](int index){
        auto& slot=state->slots[index];
        state->syncing=true;
        auto items=slot.list.Items();
        items.Clear();
        items.Append(box_value(hstring(label(L"Current image"))));
        if(!slot.bytes.empty())items.Append(box_value(hstring(slot.title)));
        slot.first=int(items.Size());
        for(auto& item:state->rows)
            items.Append(box_value(hstring(std::wstring(catalogName(item.source))+L"  ·  "+item.title)));
        slot.list.SelectedIndex(slot.first-1);
        state->syncing=false;
    };
    auto search=[state,query,status,populate,update,current,restore] {
        if(!current())return;
        std::wstring title(query.Text());
        if(title.find_first_not_of(L" \t")==std::wstring::npos)return;
        state->searched=true;
        state->rows.clear();
        state->requests.clear();
        for(int i=0;i<2;++i){
            auto& part=state->slots[i];
            if(part.pending.valid()){
                part.pending={};
                if(part.bytes.empty())restore(i);
                else{preview(part.image,part.bytes);part.hint.Text(L"");}
            }
            populate(i);
        }
        update();
        status.Text(label(L"Searching catalogs…"));
        state->lookup=background([title]{return searchCatalogs(title);});
    };
    root.FindName(L"ArtSearch").as<Button>().Click([search](auto&&,auto&&){search();});
    for(int i=0;i<2;++i){
        auto& slot=state->slots[i];
        slot.list=root.FindName(i?L"BannerSource":L"ArtResults").as<ComboBox>();
        slot.image=root.FindName(i?L"ArtHero":L"ArtPoster").as<Image>();
        slot.hint=root.FindName(i?L"BannerHint":L"CoverHint").as<TextBlock>();
        slot.list.SelectionChanged([=,this](auto&&,auto&&){
            if(state->syncing || !current())return;
            auto& part=state->slots[i];
            int n=part.list.SelectedIndex();
            if(n<0)return;
            status.Text(L"");
            story.IsChecked(false);
            if(n==0){
                restore(i);
                if(part.first>1)populate(i);
            }else if(n>=part.first){
                auto row=size_t(n-part.first);
                if(row>=state->rows.size())return;
                auto& request=state->requests[row];
                if(!request.valid())request=background([item=state->rows[row],base=library.base,lang=rse::i18n::languageCode()]{
                    return catalogPictures(item,base,lang);
                }).share();
                part.pending=request;
                part.image.Source(nullptr);
                part.hint.Text(label(L"Searching catalogs…"));
            }else{
                part.pending={};
                preview(part.image,part.bytes);
                part.hint.Text(L"");
            }
            update();
        });
        root.FindName(i?L"ChooseBanner":L"ChooseCover").as<Button>().Click([=](auto&&,auto&&){
            if(!current())return;
            try{
                auto file=chooseArtFile(owner,i==1);
                if(file.empty() || !current())return;
                auto bytes=rse::profiles::image(file);
                auto& part=state->slots[i];
                preview(part.image,bytes);
                part.pending={};
                part.bytes=std::move(bytes);
                part.title=file.filename().wstring();
                part.story.clear();
                part.hint.Text(L"");
                status.Text(L"");
                populate(i);
                update();
            }catch(...){status.Text(label(L"Check the file format, size and permissions."));}
        });
    }
    auto reset=[this,state,restore,populate,update,status,story]{
        auto& game=library.games.at(selected);
        state->saved[0]=game.coverFile;
        state->saved[1]=game.bannerFile;
        for(int i=0;i<2;++i){restore(i);populate(i);}
        story.IsChecked(false);
        status.Text(L"");
        update();
    };
    apply.Click([=,this](auto&&,auto&&){
        if(!current() || !apply.IsEnabled())return;
        auto& game=library.games[selected];
        auto cover=game.coverFile,banner=game.bannerFile,oldStory=game.artStory;
        try{
            auto dir=library.base/L"user-data/compat/artwork";
            auto& a=state->slots[0];
            auto& b=state->slots[1];
            if(!a.bytes.empty())game.coverFile=rse::profiles::install(dir,a.bytes);
            if(!b.bytes.empty())game.bannerFile=rse::profiles::install(dir,b.bytes);
            if(story.IsChecked().Value())game.artStory=a.story.empty()?b.story:a.story;
            library.save();
        }catch(...){
            game.artStory.swap(oldStory);
            game.coverFile.swap(cover);
            game.bannerFile.swap(banner);
            status.Text(label(L"Cannot save profile."));
            return;
        }
        filterGames();
        showArtwork();
        describeGame();
        reset();
        status.Text(label(L"Artwork saved."));
    });
    timer.Tick([=,this](auto&&,auto&&){
        if(selected>=library.games.size() || !root.FindName(L"Profile").as<StackPanel>().IsLoaded())return;
        auto& game=library.games[selected];
        auto ready=[](auto& task){return task.valid() && task.wait_for(std::chrono::seconds(0))==std::future_status::ready;};
        try{
            if(!current()){
                state->key=key();
                state->searched=false;
                state->lookup={};
                state->requests.clear();
                state->rows.clear();
                query.Text(game.name);
                reset();
            }else if(game.coverFile!=state->saved[0] || game.bannerFile!=state->saved[1])reset();
            if(!game.steamId && group.Visibility()==Visibility::Visible && !state->searched && library.showCovers &&
               (game.coverFile.empty() || game.bannerFile.empty()))search();
            if(ready(state->lookup)){
                state->rows=state->lookup.get();
                for(int i=0;i<2;++i)populate(i);
                status.Text(state->rows.empty()?label(L"No matching artwork."):label(L"Select a title to preview its artwork."));
            }
            for(int i=0;i<2;++i){
                auto& part=state->slots[i];
                if(!ready(part.pending))continue;
                auto task=std::move(part.pending);
                try{
                    const auto& pair=task.get();
                    const auto& data=i?pair.banner:pair.cover;
                    if(!data.empty()){
                        preview(part.image,data);
                        part.bytes=data;
                        part.title=std::wstring(unbox_value<hstring>(part.list.SelectedItem()));
                        part.story=pair.story;
                        if(part.first>1)populate(i);
                        part.hint.Text(L"");
                        update();
                        continue;
                    }
                    status.Text(label(L"No matching artwork."));
                }catch(...){status.Text(label(L"Artwork unavailable. Try again."));}
                state->requests.erase(size_t(part.list.SelectedIndex()-part.first));
                if(part.bytes.empty())restore(i);
                else{preview(part.image,part.bytes);part.hint.Text(L"");}
                populate(i);
                update();
            }
        }catch(...){
            state->syncing=false;
            status.Text(label(L"Artwork unavailable. Try again."));
        }
    });
}
