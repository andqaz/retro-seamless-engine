/**
 * Команды карточки игры и системные диалоги Windows.
 * Выбор профиля не запускает игру. Путь к локальной игре всегда выбирает получатель.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <shobjidl.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.Data.Json.h>
#include "dashboard.hpp"
#include "profile_archive.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;
using rse::i18n::label;
namespace fs=std::filesystem;

namespace {
fs::path chooseFile(HWND owner,const wchar_t* title,COMDLG_FILTERSPEC filter,std::wstring name={}) {
    const bool save=!name.empty();
    com_ptr<IFileDialog> dialog;
    check_hresult(CoCreateInstance(save?CLSID_FileSaveDialog:CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(dialog.put())));
    check_hresult(dialog->SetFileTypes(1,&filter));
    check_hresult(dialog->SetOptions(FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|FOS_PATHMUSTEXIST|
        (save?FOS_OVERWRITEPROMPT|FOS_STRICTFILETYPES:FOS_FILEMUSTEXIST)));
    check_hresult(dialog->SetTitle(title));
    if(save) {
        check_hresult(dialog->SetDefaultExtension(L"rseprofile"));
        for(auto& ch:name)if(ch<32 || wcschr(L"\\/:*?\"<>|",ch))ch=L'_';
        check_hresult(dialog->SetFileName((name+L".rseprofile").c_str()));
    }
    auto result=dialog->Show(owner);
    if(result==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};
    check_hresult(result);
    com_ptr<IShellItem> item;
    check_hresult(dialog->GetResult(item.put()));
    PWSTR path{};
    check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH,&path));
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> owned(path,CoTaskMemFree);
    return path;
}
}

fs::path Dashboard::chooseGog(HWND owner) {
    return chooseFile(owner,L"GOG · goggame-*.info",{L"GOG",L"goggame-*.info"});
}

fs::path Dashboard::chooseExe(HWND owner,const wchar_t* title) {
    return chooseFile(owner,label(title),{label(L"Windows games"),L"*.exe"});
}

void Dashboard::setupSharing(HWND owner) {
    auto bind=[this,owner](const wchar_t* key,auto action) {
        root.FindName(key).as<Button>().Click([this,owner,action](auto&&,auto&&){
            if(preparation.valid() || library.running()) {
                MessageBoxW(owner,label(L"Close the game first."),L"RSE",MB_ICONINFORMATION);
                return;
            }
            try {action();}
            catch(const hresult_error& e) {
                MessageBoxW(owner,label(e.message().c_str()),L"RSE",MB_ICONWARNING);
            } catch(const std::exception&) {
                MessageBoxW(owner,label(L"Check the file format, size and permissions."),L"RSE",MB_ICONWARNING);
            }
        });
    };
    auto refresh=[this](unsigned index) {
        root.FindName(L"GameSearch").as<TextBox>().Text(L"");
        filterGames();
        openGame(index);
        root.FindName(L"Welcome").as<NavigationViewItem>().Visibility(Visibility::Collapsed);
    };
    for(bool banner:{false,true}) {
        bind(banner?L"ChooseBanner":L"ChooseCover",[this,banner,owner,refresh] {
            auto file=chooseFile(owner,label(banner?L"Choose banner":L"Choose cover"),{L"PNG / JPEG",L"*.png;*.jpg;*.jpeg"});
            if(file.empty())return;
            library.setArtwork(selected,banner,file);
            refresh(selected);
        });
    }
    bind(L"ClearArtwork",[this,refresh] {
        auto& g=library.games.at(selected);
        auto cover=std::move(g.coverFile),banner=std::move(g.bannerFile);
        g.coverFile.clear();
        g.bannerFile.clear();
        try {library.save();}
        catch(...) {g.coverFile.swap(cover);g.bannerFile.swap(banner);throw;}
        refresh(selected);
    });
    COMDLG_FILTERSPEC profile{L"RSE",L"*.rseprofile"};
    bind(L"ExportProfile",[this,owner,profile] {
        auto file=chooseFile(owner,label(L"Export profile"),profile,library.games.at(selected).name);
        if(file.empty())return;
        library.exportGame(selected,file);
        profileMessage(label(L"Profile exported."));
    });
    bind(L"ImportProfile",[this,owner,profile,refresh] {
        root.FindName(L"SteamLibrary").as<Button>().Flyout().Hide();
        auto file=chooseFile(owner,label(L"Import profile"),profile);
        if(file.empty())return;
        auto package=rse::profiles::Archive::open(file);
        auto meta=Windows::Data::Json::JsonObject::Parse(to_hstring(package.json));
        fs::path exe;
        if(meta.GetNamedString(L"game")==L"local") {
            exe=chooseExe(owner,L"Locate the game executable");
            if(exe.empty())return;
        }
        if(MessageBoxW(owner,label(L"Apply this profile? Existing settings for this game will be replaced."),L"RSE",
                       MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
        refresh(library.importGame(file,exe));
        profileMessage(label(L"Profile imported."));
    });
}
