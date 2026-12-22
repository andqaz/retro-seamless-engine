/**
 * Проверяет подключение официальных ресурсов без запуска игры.
 * Читает установленный набор при наличии аргумента и работает только во временной папке.
 */
#include "../launcher/asset_pack.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <chrono>

namespace fs=std::filesystem;
using namespace rse::assets;

/// Проверяет отсутствие пакета и защиту сторонних файлов, затем цикл подключения Valve HD.
int wmain(int argc,wchar_t** argv) {
    auto root=fs::temp_directory_path()/("rse-assets-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(root))return 1;
    auto runtime=root/"rse_runtime";
    auto active=runtime/"models";
    fs::create_directory(runtime);
    assert(!available(root));
    apply(root,true);
    assert(!fs::exists(active));
    if(argc==2) {
        assert(available(argv[1]));
        auto source=root/"valve_hd/models";
        fs::create_directories(source);
        for(auto& file:fs::directory_iterator(fs::path(argv[1])/"valve_hd/models"))
            if(file.path().extension()==".mdl")fs::copy_file(file.path(),source/file.path().filename());
        assert(available(root));
        apply(root,false);
        assert(!fs::exists(active));
        apply(root,true);
        apply(root,true);
        assert(fs::exists(active/"scientist10.mdl") && !fs::exists(runtime/"liblist.gam"));
        apply(root,false);
        assert(!fs::exists(active));
        apply(root,true);
        assert(fs::is_regular_file(active/"barney.mdl"));
        std::ofstream(source/"scientist10.mdl",std::ios::binary|std::ios::in).put('X');
        assert(!available(root));
        apply(root,true);
        assert(!fs::exists(active));
        fs::remove(source/"scientist10.mdl");
        assert(!available(root));
        fs::copy_file(fs::path(argv[1])/"valve_hd/models/scientist10.mdl",source/"scientist10.mdl");
        auto player=active/"player";
        fs::create_directories(player);
        std::ofstream(player/"remapped.bmp")<<"preview";
        apply(root,true);
        apply(root,true);
        assert(fs::exists(active/"barney.mdl") && fs::file_size(player/"remapped.bmp")==7);
        apply(root,false);
        assert(!fs::exists(active/"barney.mdl") && fs::file_size(player/"remapped.bmp")==7);
        apply(root,true);
        std::ofstream(player/"custom.mdl")<<"custom";
        bool protectedPlayer=false;
        try {apply(root,false);}catch(const fs::filesystem_error&) {protectedPlayer=true;}
        assert(protectedPlayer && fs::file_size(player/"custom.mdl")==6);
        fs::remove(player/"custom.mdl");
        apply(root,false);
        std::ofstream(active/"private.mdl")<<"test";
        bool blocked=false;
        try {apply(root,true);}catch(const fs::filesystem_error&) {blocked=true;}
        assert(blocked && fs::file_size(active/"private.mdl")==4);
        apply(root,false);
        assert(fs::exists(active/"private.mdl"));
        std::cout<<"Valve HD activation, cache, corruption, missing sequence and conflict passed\n";
    }
    fs::remove_all(root);
    std::cout<<"Base fallback passed\n";
}
