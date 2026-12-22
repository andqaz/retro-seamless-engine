/**
 * Проверяет оба формата кэша Steam и независимость изображений разных AppID.
 * Флаг --online дополнительно проверяет фактическую загрузку из каталога Steam.
 */
#include "../launcher/steam_library.hpp"
#include "../launcher/steam_art.hpp"
#include <winrt/base.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <cassert>

namespace fs=std::filesystem;

int main(int argc,char** argv) {
    winrt::init_apartment();
    const auto dir=fs::temp_directory_path()/("rse-steam-art-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto hashed=dir/"42"/std::string(40,'a');
    fs::create_directories(hashed);
    std::ofstream(hashed/"library_600x900.jpg").put('a');
    std::ofstream(dir/"42"/"library_hero.jpg").put('b');
    std::ofstream(dir/"42"/(std::string(40,'b')+".jpg")).put('c');
    std::ofstream(dir/"43_header.jpg").put('d');
    const auto art=rse::steam::cachedArt(42,dir);
    assert(art.cover.parent_path()==hashed && art.hero.filename()=="library_hero.jpg");
    assert(!art.icon.empty() && art.header.empty());
    assert(rse::steam::cachedArt(43,dir).header.filename()=="43_header.jpg");
    assert(rse::steam::cachedArt(44,dir).cover.empty());
    fs::remove_all(dir);
    std::cout<<"Steam cache checks passed\n";
    if(argc==2 && std::string_view(argv[1])=="--online") {
        for(const auto& app:rse::steam::installed()) {
            auto id=app.appId;
            if(id==228980)continue; // Steamworks Common Redistributables не является игрой.
            const auto images=rse::art::download(id,true,true,true);
            std::cout<<id<<" "<<images.cover.size()<<" "<<images.banner.size()<<" "<<images.icon.size()<<std::endl;
            if(images.cover.empty() || images.banner.empty() || images.icon.empty())return 1;
        }
    }
}
