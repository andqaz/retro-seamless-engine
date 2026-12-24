/**
 * Проверяет сохранение счётчика и качества в изолированном профиле.
 * Работает с копией JSON, не запускает игры и не меняет библиотеку игрока.
 */
#define NOMINMAX
#include "../launcher/library.hpp"
#include <winrt/base.h>
#include <cstdio>

int wmain(int argc,wchar_t** argv) {
    winrt::init_apartment();
    if(argc!=2)return 2;
    namespace fs=std::filesystem;
    auto folder=fs::temp_directory_path()/(L"RSE-FPS-"+std::to_wstring(GetCurrentProcessId()));
    if(!fs::create_directory(folder))return 3;
    fs::create_directories(folder/L"user-data/compat");
    fs::copy_file(argv[1],folder/L"user-data/compat/settings.json");
    size_t count{};
    {
        GameLibrary profile(folder);
        for(auto& g:profile.games) {
            g.showFps=count%2!=0;
            g.engineQuality=int(count%5);
            ++count;
        }
        profile.save();
    }
    GameLibrary loaded(folder);
    if(loaded.games.size()!=count)return 4;
    unsigned steam{},gog{},local{};
    for(size_t i=0;i<count;++i) {
        auto& g=loaded.games[i];
        if(g.showFps!=(i%2!=0) || g.engineQuality!=int(i%5))return 5;
        if(g.steamId)++steam;
        else if(g.gogId)++gog;
        else ++local;
    }
    printf("Verified %zu profiles, Steam %u, GOG %u, other %u\n",count,steam,gog,local);
    fs::remove_all(folder);
    return 0;
}
