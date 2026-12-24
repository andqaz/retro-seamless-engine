/**
 * Домашняя библиотека WinUI. Использует индексы отфильтрованного списка,
 * не меняет порядок профилей. Эффекты карточек выполняются композитором.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <wincodec.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Microsoft.UI.Composition.h>
#include <winrt/Microsoft.UI.Xaml.Hosting.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include "dashboard.hpp"
#include "gog_art.hpp"
#include "localization.hpp"
#include <fstream>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
using Hosting::ElementCompositionPreview;
using rse::i18n::label;
void loadCardStory(TextBlock const&,unsigned);
namespace {
using Color=Windows::UI::Color;
// Учитываем насыщенность и яркость, чтобы чёрные поля постера не гасили свечение.
Color accent(const std::filesystem::path& file) {
    Color result{255,105,164,241};
    if(file.empty())return result;
    com_ptr<IWICImagingFactory> factory;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put()))))return result;
    com_ptr<IWICBitmapDecoder> decoder;
    com_ptr<IWICBitmapFrameDecode> frame;
    com_ptr<IWICBitmapScaler> scaler;
    com_ptr<IWICBitmapSource> rgb;
    BYTE pixels[8*8*3]{};
    if(FAILED(factory->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,decoder.put())) ||
       FAILED(decoder->GetFrame(0,frame.put())) || FAILED(factory->CreateBitmapScaler(scaler.put())) ||
       FAILED(scaler->Initialize(frame.get(),8,8,WICBitmapInterpolationModeFant)) ||
       FAILED(WICConvertBitmapSource(GUID_WICPixelFormat24bppRGB,scaler.get(),rgb.put())) ||
       FAILED(rgb->CopyPixels(nullptr,24,sizeof(pixels),pixels)))return result;
    int best=0;
    for(unsigned i=0;i<sizeof(pixels);i+=3){
        auto r=pixels[i],g=pixels[i+1],b=pixels[i+2];
        int hi=std::max({r,g,b}),score=hi*(hi-std::min({r,g,b}));
        if(score<=best)continue;
        best=score;
        result={255,BYTE(255*r/hi),BYTE(255*g/hi),BYTE(255*b/hi)};
    }
    return result;
}
void animate(FrameworkElement element,float opacity,float y) {
    ElementCompositionPreview::SetIsTranslationEnabled(element,true);
    auto visual=ElementCompositionPreview::GetElementVisual(element);
    auto fade=visual.Compositor().CreateScalarKeyFrameAnimation();
    auto lift=visual.Compositor().CreateVector3KeyFrameAnimation();
    fade.Duration(std::chrono::milliseconds(175));
    lift.Duration(std::chrono::milliseconds(215));
    fade.InsertKeyFrame(1,opacity);
    lift.InsertKeyFrame(1,{0,y,0});
    fade.Target(L"Opacity");
    lift.Target(L"Translation");
    element.StartAnimation(fade);
    element.StartAnimation(lift);
}
void highlight(Grid const& card,bool active) {
    const bool fallback=!card.FindName(L"Poster").as<Image>().Source();
    animate(card.FindName(L"Tile").as<Grid>(),1,active?-6.f:0.f);
    animate(card.FindName(L"Outline").as<Border>(),active?.92f:0.f,0);
    animate(card.FindName(L"Glass").as<Border>(),active?.74f:0.f,0);
    animate(card.FindName(L"Caption").as<StackPanel>(),active || fallback?1.f:0.f,active || fallback?0.f:24.f);
    animate(card.FindName(L"Glow").as<Grid>(),active?1.f:.15f,0);
}
void decorate(Grid const& card,const std::filesystem::path& path) {
    auto color=accent(path);
    auto glow=card.FindName(L"Glow").as<Grid>();
    auto compositor=ElementCompositionPreview::GetElementVisual(glow).Compositor();
    auto shape=compositor.CreateSpriteVisual();
    // Маска следует за размером и скруглением обложки, не затрагивая поля ячейки.
    shape.RelativeSizeAdjustment({1,1});
    auto shadow=compositor.CreateDropShadow();
    shadow.Mask(card.FindName(L"PosterMask").as<Shapes::Rectangle>().GetAlphaMask());
    shadow.BlurRadius(15);
    shadow.Opacity(.85f);
    shadow.Color(color);
    shape.Shadow(shadow);
    ElementCompositionPreview::SetElementChildVisual(glow,shape);
    card.FindName(L"Outline").as<Border>().BorderBrush(Media::SolidColorBrush(color));
    if(!path.empty()){
        Media::Imaging::BitmapImage poster;
        poster.DecodePixelWidth(360);
        poster.UriSource(Windows::Foundation::Uri(L"file:///"+path.generic_wstring()));
        card.FindName(L"Poster").as<Image>().Source(poster);
    }
    glow.Opacity(.15);
    auto caption=card.FindName(L"Caption").as<StackPanel>();
    if(path.empty())caption.Opacity(1);
    else {
        ElementCompositionPreview::SetIsTranslationEnabled(caption,true);
        caption.Translation({0,24,0});
    }
}
}

void Dashboard::setupHome(){
    root.FindName(L"HomeButton").as<Button>().Click([this](auto&&,auto&&){showHome();});
    setupFilters();
    root.FindName(L"HomeCards").as<GridView>().ItemClick([this](auto&&,ItemClickEventArgs const& args){
        openGame(unbox_value<unsigned>(args.ClickedItem().as<Grid>().Tag()));
    });
}

void Dashboard::showHome(){
    if(std::none_of(library.games.begin(),library.games.end(),[](const Game& game){return game.available;}))return;
    auto nav=root.FindName(L"Nav").as<NavigationView>();
    nav.SelectedItem(nullptr);
    root.FindName(L"GameList").as<ListView>().SelectedIndex(-1);
    for(auto name:{L"Profile",L"SettingsPage",L"EmptyLibrary"})
        root.FindName(name).as<StackPanel>().Visibility(Visibility::Collapsed);
    root.FindName(L"HomePage").as<StackPanel>().Visibility(Visibility::Visible);
    refreshHome();
    root.FindName(L"Scroller").as<ScrollViewer>().ChangeView(nullptr,0.,nullptr,true);
    if(nav.DisplayMode()!=NavigationViewDisplayMode::Expanded)nav.IsPaneOpen(false);
}

void Dashboard::refreshHome(){
    auto grid=root.FindName(L"HomeCards").as<GridView>();
    grid.Items().Clear();
    root.FindName(L"EmptyFilter").as<TextBlock>().Visibility(root.FindName(L"GameList").as<ListView>().Items().Size()?Visibility::Collapsed:Visibility::Visible);
    auto layout=root.Resources().Lookup(box_value(L"LibraryCard")).as<DataTemplate>();
    for(auto item:root.FindName(L"GameList").as<ListView>().Items()){
        auto i=unbox_value<unsigned>(item);
        const auto& game=library.games.at(i);
        auto card=layout.LoadContent().as<Grid>();
        card.Tag(item);
        card.FindName(L"CardTitle").as<TextBlock>().Text(game.name);
        Automation::AutomationProperties::SetName(card,game.name);
        auto file=library.showCovers?library.artwork(i):std::filesystem::path{};
        if(file.empty() && library.showCovers)file=library.artwork(i,true);
        decorate(card,file);
        auto story=card.FindName(L"Story").as<TextBlock>();
        story.Text(game.artStory);
        if(game.gogId && game.artStory.empty()){
            std::ifstream input(rse::gog::cache(library.base,game.gogId)/(rse::i18n::languageCode()+L".txt"));
            std::string line;
            if(std::getline(input,line))story.Text(to_hstring(line));
        }
        if(story.Text().empty())story.Text(game.steamId?L"Steam":game.gogId?L"GOG":label(L"Local game"));
        card.PointerEntered([id=game.artStory.empty()?game.steamId:0](auto&& sender,auto&&){
            auto tile=sender.template as<Grid>();
            highlight(tile,true);
            if(id)loadCardStory(tile.FindName(L"Story").template as<TextBlock>(),id);
        });
        card.PointerExited([](auto&& sender,auto&&){highlight(sender.template as<Grid>(),false);});
        grid.Items().Append(card);
    }
}
