/**
 * Галерея пар RSE Enhance. Совмещает изображения в общей области WinUI
 * и меняет только прямоугольник отсечения, не перезагружая PNG при движении.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <shellapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <algorithm>
#include <fstream>
#include "dashboard.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
namespace fs=std::filesystem;

void Dashboard::setupGallery() {
    root.FindName(L"TestScene").as<Button>().Click([this](auto&&,auto&&){launch(true);});
    root.FindName(L"TabPage4").as<StackPanel>().RegisterPropertyChangedCallback(UIElement::VisibilityProperty(),[this](auto&&,auto&&){
        if(root.FindName(L"TabPage4").as<StackPanel>().Visibility()!=Visibility::Visible)return;
        if(galleryDirty) loadGallery();
    });
    root.FindName(L"Pairs").as<ComboBox>().SelectionChanged([this](auto&&,auto&&){
        displayPair();
        const auto i=static_cast<size_t>(root.FindName(L"Pairs").as<ComboBox>().SelectedIndex());
        if(!loading && i<pairs.size()) {
            library.games.at(selected).comparisonPair=pairs[i].filename().wstring();
            commitProfile();
        }
    });
    root.FindName(L"PairFolder").as<Button>().Click([this](auto&&,auto&&){
        auto i=static_cast<size_t>(root.FindName(L"Pairs").as<ComboBox>().SelectedIndex());
        if(i<pairs.size()) ShellExecuteW(nullptr,L"open",pairs[i].c_str(),nullptr,nullptr,SW_SHOWNORMAL);
    });
    root.FindName(L"BeforeLayer").as<Grid>().Clip(Media::RectangleGeometry{});
    root.FindName(L"PairView").as<Grid>().SizeChanged([this](auto&&,auto&&){wipe();});
    auto slider=root.FindName(L"Wipe").as<Slider>();
    slider.ValueChanged([this](auto&&,auto&&){
        wipe();
        if(loading)return;
        auto& game=library.games.at(selected);
        game.comparisonPosition=int(root.FindName(L"Wipe").as<Slider>().Value());
        commitProfile();
    });
    auto preset=[this,slider](const wchar_t* name,double value){
        root.FindName(name).as<Button>().Click([slider,value](auto&&,auto&&){slider.Value(value);});
    };
    preset(L"OnlyBefore",100);
    preset(L"BothFrames",50);
    preset(L"OnlyAfter",0);
}

void Dashboard::wipe() {
    auto view=root.FindName(L"PairView").as<Grid>();
    auto pos=root.FindName(L"Wipe").as<Slider>().Value();
    float x=float(view.ActualWidth()*pos/100.);
    root.FindName(L"BeforeLayer").as<Grid>().Clip().as<Media::RectangleGeometry>().Rect(
        {0,0,x,float(view.ActualHeight())});
    auto divider=root.FindName(L"Divider").as<Border>();
    divider.Margin({x,0,0,0});
    divider.Visibility(pos>0 && pos<100?Visibility::Visible:Visibility::Collapsed);
}

void Dashboard::loadGallery() {
    galleryDirty=false;
    auto list=root.FindName(L"Pairs").as<ComboBox>();
    pairs.clear();
    list.Items().Clear();
    std::error_code ec;
    auto folder=library.comparisons(selected);
    auto complete=[](const fs::path& dir){
        std::error_code error;
        return fs::is_regular_file(dir/L"before.png",error) && fs::is_regular_file(dir/L"after.png",error);
    };
    for(fs::directory_iterator it(folder,ec);!ec && it!=fs::directory_iterator();it.increment(ec)) {
        auto dir=it->path();
        if(dir.extension()!=L".pending" && complete(dir)) pairs.push_back(dir);
    }
    // Отобранные сцены идут по номеру, личные снимки — от новых к старым.
    std::sort(pairs.begin(),pairs.end(),[](const fs::path& a,const fs::path& b){
        const bool first=a.filename().native().starts_with(L"Gameplay ");
        const bool second=b.filename().native().starts_with(L"Gameplay ");
        if(first!=second) return first;
        return first?a<b:a>b;
    });
    auto archived=library.base/L"user-data/compat/comparison";
    if(library.games[selected].id==L"quake3" && complete(archived)) pairs.push_back(archived);
    for(auto& dir:pairs) {
        auto label=dir==archived?rse::i18n::label(L"Quake III · four · archived test"):dir.filename().wstring();
        if(label.starts_with(L"Gameplay ")) {
            std::ifstream info(dir/L"settings.txt");
            std::string caption;
            std::getline(info,caption);
            auto source=caption.find("Steam Store")!=std::string::npos?rse::i18n::label(L"Steam Store"):
                caption.find("FED2k")!=std::string::npos?L"FED2k":rse::i18n::label(L"Local frame");
            label+=std::wstring(L"  ·  ")+source;
        }
        list.Items().Append(box_value(hstring(label)));
    }
    list.IsEnabled(!pairs.empty());
    root.FindName(L"PairFolder").as<Button>().IsEnabled(!pairs.empty());
    int choice=pairs.empty()?-1:0;
    const auto& game=library.games.at(selected);
    for(size_t i=0;i<pairs.size();++i)
        if(pairs[i].filename().wstring()==game.comparisonPair)choice=int(i);
    const bool prior=loading;
    loading=true;
    list.SelectedIndex(choice);
    loading=prior;
    if(pairs.empty()) displayPair();
}

void Dashboard::displayPair() {
    auto i=static_cast<size_t>(root.FindName(L"Pairs").as<ComboBox>().SelectedIndex());
    auto before=root.FindName(L"BeforeImage").as<Image>();
    auto after=root.FindName(L"AfterImage").as<Image>();
    auto panel=root.FindName(L"PreviewPanel").as<StackPanel>();
    panel.Visibility(i<pairs.size()?Visibility::Visible:Visibility::Collapsed);
    before.Source(nullptr);
    after.Source(nullptr);
    if(i>=pairs.size()) return;
    auto source=[&](const wchar_t* name){
        auto path=(pairs[i]/name).generic_wstring();
        return Media::Imaging::BitmapImage(Windows::Foundation::Uri(L"file:///"+path));
    };
    std::error_code ec;
    auto first=fs::last_write_time(pairs[i]/L"before.png",ec);
    if(ec) return;
    auto last=fs::last_write_time(pairs[i]/L"after.png",ec);
    if(ec) return;
    // Кэшируем только недавно просмотренные пары. Версия файлов входит в ключ.
    auto found=std::find_if(previews.begin(),previews.end(),[&](const auto& p){
        return p.folder==pairs[i] && p.beforeTime==first && p.afterTime==last;
    });
    if(found==previews.end()) {
        previews.push_front({pairs[i],first,last,source(L"before.png"),source(L"after.png")});
    } else if(found!=previews.begin()) {
        std::rotate(previews.begin(),found,found+1);
    }
    before.Source(previews.front().before);
    after.Source(previews.front().after);
    const size_t limit=library.previewCache==1?2:library.previewCache==2?6:0;
    while(previews.size()>limit) previews.pop_back();
    std::ifstream file(pairs[i]/L"settings.txt");
    std::string line;
    std::getline(file,line);
    root.FindName(L"PairSettings").as<TextBlock>().Text(
        line.empty()?hstring(rse::i18n::label(L"Archived capture · OpenGL · Vivid")):to_hstring(line));
    const auto saved=library.games.at(selected).comparisonPosition;
    const bool prior=loading;
    loading=true;
    root.FindName(L"Wipe").as<Slider>().Value(saved>=0?saved:library.comparisonMode==1?100.:library.comparisonMode==2?0.:50.);
    loading=prior;
    wipe();
}
