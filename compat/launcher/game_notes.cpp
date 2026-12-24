/**
 * Описания из магазина Steam и подсказки для оценки обработки RSE.
 * Текущий профиль отделён от параметров ранее записанных снимков.
 */
#include "gog_art.hpp"
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include "dashboard.hpp"
#include "localization.hpp"
#include "steam_art.hpp"
#include <map>
#include <fstream>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace {
// Обращения к кешу и элементам WinUI выполняются только в UI-потоке.
winrt::fire_and_forget showStory(winrt::Microsoft::UI::Xaml::Controls::TextBlock block,unsigned id) {
    using namespace winrt;
    using Microsoft::UI::Xaml::Visibility;
    try {
        if(unbox_value_or<unsigned>(block.Tag(),UINT_MAX)==id) co_return;
        block.Tag(box_value(id));
        block.Visibility(Visibility::Collapsed);
        block.Text(L"");
        if(!id) co_return;
        static std::map<unsigned,std::wstring> cache;
        if(!cache.contains(id)) {
            apartment_context ui;
            const auto code=rse::i18n::languageCode();
            co_await resume_background();
            auto text=rse::art::description(id,code);
            co_await ui;
            cache.emplace(id,std::move(text));
        }
        if(unbox_value_or<unsigned>(block.Tag(),0u)==id && !cache.at(id).empty()) {
            block.Text(cache.at(id));
            block.Visibility(Visibility::Visible);
        }
    } catch(...) { OutputDebugStringW(L"RSE: Steam description unavailable.\n"); }
}

struct Note { const wchar_t* id; const wchar_t* inspect; };
constexpr Note notes[]={
    {L"steam-70",L"Compare concrete textures, hazard stripes and dim corridors. Choose a window size and engine limit below."},
    {L"steam-10",L"Check distant signs, brickwork and the crosshair. Choose a window size and engine limit below."},
    {L"steam-2229850",L"Inspect unit outlines and sidebar text. Archived comparisons show the filter applied to a saved image."},
    {L"steam-2229880",L"Compare isometric terrain, glowing crystals and small unit sprites. Keep edge smoothing low."},
    {L"steam-2229890",L"Check building textures and distant terrain against the original. Watch for halos on signs."},
    {L"steam-24790",L"Compare vehicle detail, glowing fields and shadows under structures. Check the command bar for softened lettering."},
    {L"steam-4500",L"Compare weathered buildings, foliage and indoor shadows. Keep dark areas dark enough for the original atmosphere."},
    {L"steam-2427410",L"Check foliage and fine textures before increasing sharpness. The game already includes visual enhancements."},
    {L"generals",L"Compare road markings, building roofs and terrain. Watch small unit icons for excess sharpening."},
    {L"zero",L"Look at vehicle outlines, tracks and smoke. Check that the command bar remains legible."},
    {L"emperor",L"Compare dune ridges, shaded vehicles and base structures. Lighting adjusts dark tones without adding new shadows."},
    {L"quake3",L"Look at brickwork, curved arches and dark corridors. Check the crosshair and HUD edges."},
    {L"doom",L"Compare wall panels and shadows. Check sprite silhouettes and small status numbers for softened pixels."},
    {L"quake",L"Compare dark stone, timber and torchlit recesses. Check that the shadows still have depth."},
    {L"quake2",L"Compare metal seams, vents and grates. Check for halos around bright lights."},
    {L"ut99",L"Compare distant platforms, metal trim and signs. Check the readability of the scoreboard."},
    {L"dune",L"Inspect sand tiles, infantry and selection outlines. Low edge smoothing helps preserve pixel art."},
    {L"cnc",L"Compare terrain tiles, tiny units and sidebar lettering. Avoid smoothing away single-pixel lines."},
};
}

/// Использует общий кеш описаний Steam только после наведения на карточку.
void loadCardStory(winrt::Microsoft::UI::Xaml::Controls::TextBlock const& block,unsigned app) {
    showStory(block,app);
}

void Dashboard::describeGame() {
    using namespace winrt::Microsoft::UI::Xaml::Controls;
    const auto& game=library.games[selected];
    auto inspect=rse::i18n::label(L"Compare textures and dark areas against the original. Check text, silhouettes and fine lines.");
    auto key=game.steamId?L"steam-"+std::to_wstring(game.steamId):game.id;
    for(auto& note:notes) if(key==note.id) {
        inspect=note.inspect;
        break;
    }
    auto story=root.FindName(L"GameStory").as<TextBlock>();
    auto gogScreens=root.FindName(L"GogScreens").as<StackPanel>();
    using winrt::Microsoft::UI::Xaml::Visibility;
    gogScreens.Visibility(Visibility::Collapsed);
    gogScreens.Children().Clear();
    if(!game.artStory.empty()) {
        story.Tag(nullptr);
        story.Text(game.artStory);
        story.Visibility(Visibility::Visible);
    } else if(!game.gogId)showStory(story,game.steamId);
    else {
        story.Tag(nullptr);
        story.Visibility(Visibility::Collapsed);
        story.Text(L"");
        auto dir=rse::gog::cache(library.base,game.gogId);
        std::ifstream input(dir/(rse::i18n::languageCode()+L".txt"),std::ios::binary);
        std::string text;
        if(input && std::getline(input,text) && !text.empty()) {
            story.Text(winrt::to_hstring(text));
            story.Visibility(Visibility::Visible);
        }
        if(library.showCovers)for(unsigned n=0;n<3;++n) {
            auto file=dir/(std::to_wstring(n)+L".jpg");
            std::error_code ec;
            if(!std::filesystem::is_regular_file(file,ec))continue;
            Image image;
            image.MaxHeight(260);
            image.Source(winrt::Microsoft::UI::Xaml::Media::Imaging::BitmapImage(
                winrt::Windows::Foundation::Uri(L"file:///"+file.generic_wstring())));
            gogScreens.Children().Append(image);
            gogScreens.Visibility(Visibility::Visible);
        }
    }
    root.FindName(L"CompareNotes").as<TextBlock>().Text(rse::i18n::label(inspect));
    std::wstring text=rse::i18n::label(L"Current profile");
    if(!game.enhance) text+=L" · Original output";
    else {
        auto add=[&](const wchar_t* name,int level){
            if(level) text+=L" · "+std::wstring(name)+L" "+std::to_wstring(level)+L"%";
        };
        add(rse::i18n::label(L"Sharpness"),game.detail);
        add(rse::i18n::label(L"Color"),game.color);
        if(game.neuralPass()) {
            add(rse::i18n::label(L"Edge smoothing"),game.edges);
            add(rse::i18n::label(L"Detail recovery"),game.recovery);
            add(rse::i18n::label(L"Shadow lift"),game.light);
            add(rse::i18n::label(L"Surface"),game.surface);
            add(rse::i18n::label(L"Glow"),game.glow);
            add(rse::i18n::label(L"Atmosphere"),game.atmosphere);
            add(rse::i18n::label(L"Geometry"),game.geometry);
        }
    }
    root.FindName(L"CompareRecipe").as<TextBlock>().Text(text);
}
