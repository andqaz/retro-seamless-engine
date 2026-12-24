/**
 * Проверяет разбор локальной установки GOG и защиту от выхода за её каталог.
 * С ключом --online запрашивает реальные материалы The Witcher в тестовый кеш.
 */
#include "../launcher/gog_library.hpp"
#include "../launcher/gog_art.hpp"
#include "../launcher/profile_archive.hpp"
#include <winrt/base.h>
#include <fstream>
#include <iostream>
#include <future>

int main(int argc,char** argv)try {
    namespace fs=std::filesystem;
    winrt::init_apartment();
    auto root=fs::temp_directory_path()/("rse-gog-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto game=root/"game";
    if(!fs::create_directory(root))return 6;
    fs::create_directory(game);
    auto file=game/"goggame-1207658924.info";
    std::ofstream(game/"main.exe");
    std::ofstream(game/"config.exe");
    std::ofstream(root/"outside.exe");
    std::ofstream(file)<<"\xef\xbb\xbf"<<R"({"gameId":"1207658924","name":"The Witcher","playTasks":[{"path":"config.exe"},{"isPrimary":true,"path":"main.exe"}]})";
    auto entry=rse::gog::manifest(file);
    if(entry.id!=1207658924 || entry.exe.filename()!="main.exe")return 1;
    std::ofstream(file)<<R"({"gameId":"1207658924","name":"Bad","playTasks":[{"path":"../outside.exe"}]})";
    try {rse::gog::manifest(file);return 2;}
    catch(const winrt::hresult_error&) {std::cout<<"Local manifest OK\n";}
    if(argc==2 && std::string(argv[1])=="--online") {
        auto dir=rse::gog::cache(root,entry.id);
        std::wcout<<dir.wstring()<<std::endl;
        if(!std::async(std::launch::async,[&]{return rse::gog::fetch(root,entry.id,L"ru",true);}).get())return 3;
        for(auto name:{"cover.jpg","banner.jpg","icon.png","0.jpg","1.jpg","2.jpg"})
            std::cout<<name<<" "<<rse::profiles::image(dir/name).size()<<"\n";
        if(!fs::file_size(dir/"ru.txt"))return 4;
    }
    fs::remove_all(root);
    return 0;
} catch(const winrt::hresult_error& e) {std::wcerr<<e.message().c_str();return 5;}
