/**
 * Проверяет импорт в отдельных каталогах, не запуская выбранные EXE.
 * Использует собственные тестовые файлы и читает локальные установки при наличии.
 */
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>
#include <fstream>
#include <iostream>
#include "../launcher/preparation.hpp"

namespace fs=std::filesystem;
using namespace rse;
namespace {
void require(bool value,const char* error) {
    if(!value) throw std::runtime_error(error);
}

void fixtures(const fs::path& root,const fs::path& program) {
    auto source=root/L"Свои игры/Fixture";
    auto data=root/L"RSE data";
    auto exe=source/L"vanillatd.exe";
    fs::create_directories(source);
    fs::copy_file(program,exe);
    require(!detectInstallation(exe).ready(),"missing asset");
    std::ofstream(source/L"LOCAL.MIX")<<"assets";
    std::ofstream(source/L"CONQUER.MIX")<<"bitmap";
    std::ofstream(source/L"personal.txt")<<"private";
    auto game=detectInstallation(exe);
    require(game.ready() && game.id==L"cnc","recognition");
    CopyProgress progress;
    progress.cancel=true;
    bool cancelled=false;
    try { prepareInstallation(game,data,{},progress); }
    catch(const winrt::hresult_canceled&) {cancelled=true;}
    require(cancelled && !fs::exists(data/L"cnc"),"cancel");
    progress.cancel=false;
    prepareInstallation(game,data,{},progress);
    auto copy=data/L"cnc";
    require(fs::exists(copy/L"vanillatd.exe") && !fs::exists(copy/L"personal.txt"),"isolated copy");
    require(progress.done==progress.total && progress.total>0,"byte progress");
    require(sameInstallation(copy,exe) && !fs::equivalent(exe,copy/L"vanillatd.exe"),"independent files");
    std::ofstream(copy/L"CONQUER.MIX")<<"changed";
    prepareInstallation(game,data,{},progress);
    require(fs::file_size(copy/L"CONQUER.MIX")==7 && fs::file_size(source/L"CONQUER.MIX")==6,"reuse");
    require(!detectInstallation(program).ready(),"unrecognized executable");
    auto other=root/L"other";
    fs::create_directories(other);
    fs::copy_file(program,other/L"vanillatd.exe");
    std::ofstream(other/L"LOCAL.MIX")<<"assets";
    std::ofstream(other/L"CONQUER.MIX")<<"another";
    bool blocked=false;
    try {prepareInstallation(detectInstallation(other/L"vanillatd.exe"),data,{},progress);}
    catch(const winrt::hresult_error&) {blocked=true;}
    require(blocked && fs::file_size(copy/L"CONQUER.MIX")==7,"collision");
    std::cout<<"Local preparation: recognition, fallback, cancellation, isolation, reuse and collision passed\n";
}

void quake(const fs::path& root) {
    auto source=root/L"Quake3";
    auto data=root/L"Library";
    auto modules=fs::absolute(L"../compat");
    fs::create_directories(source/L"baseq3");
    // Минимальная фикстура структуры заголовков без кода. Не запускается.
    IMAGE_DOS_HEADER dos{};
    dos.e_magic=IMAGE_DOS_SIGNATURE;
    dos.e_lfanew=sizeof(dos);
    DWORD signature=IMAGE_NT_SIGNATURE;
    IMAGE_FILE_HEADER file{};
    file.Machine=IMAGE_FILE_MACHINE_I386;
    file.Characteristics=IMAGE_FILE_EXECUTABLE_IMAGE;
    std::ofstream output(source/L"quake3.exe",std::ios::binary);
    output.write(reinterpret_cast<const char*>(&dos),sizeof(dos));
    output.write(reinterpret_cast<const char*>(&signature),sizeof(signature));
    output.write(reinterpret_cast<const char*>(&file),sizeof(file));
    output.close();
    for(int i=0;i<9;++i) std::ofstream(source/L"baseq3"/(L"pak"+std::to_wstring(i)+L".pk3"))<<"data";
    fs::create_directory(source/L"rsemesh");
    fs::create_directory(source/L"rsehd");
    std::ofstream(source/L"rsemesh/rse-models.pk3")<<"models";
    std::ofstream(source/L"rsehd/rse-textures.pk3")<<"textures";
    auto game=detectInstallation(source/L"quake3.exe");
    require(game.ready(),"Quake III profile");
    CopyProgress progress;
    bool failed=false;
    try {prepareInstallation(game,data,root/L"missing",progress);}
    catch(const winrt::hresult_error&) {failed=true;}
    require(failed && fs::is_empty(data),"missing DLL rollback");
    CopyProgress next;
    prepareInstallation(game,data,modules,next);
    require(fs::exists(data/L"quake3/rsegl.dll") && !fs::exists(source/L"rsegl.dll"),"module deployment");
    require(missingPacks(data/L"quake3",L"quake3",true,true,false).empty(),"automatic pack combination");
    require(!fs::equivalent(source/L"rsemesh/rse-models.pk3",data/L"quake3/rsefull/rse-models.pk3"),"source package isolation");
    require(availablePacks(data/L"quake3",L"quake3",true,true,true)==3,"keep available pair");
    require(availablePacks(data/L"quake3",L"quake3",true,false,true)==1,"only requested models");
    require(availablePacks(data/L"quake3",L"quake3",false,false,true)==0,"no unrequested fallback");
    auto message=missingPacks(data/L"quake3",L"quake3",true,true,true);
    require(message.find(L"rse-world.pk3")!=std::wstring::npos,"optional packs");
    std::cout<<"Quake III: missing module rollback, x86 deployment and optional packs passed\n";
}
}

int wmain(int argc,wchar_t** argv) try {
    winrt::init_apartment();
    auto root=fs::absolute(L"prepare-test-"+std::to_wstring(GetCurrentProcessId()));
    require(fs::create_directory(root),"isolated folder");
    fixtures(root,fs::absolute(argv[0]));
    quake(root);
    fs::remove_all(root);
    if(argc==2) {
        for(auto id:{L"generals",L"zero",L"emperor",L"quake3",L"quake2",L"quake",L"ut99",L"cnc",L"doom",L"dune"}) {
            auto dir=fs::absolute(fs::path(argv[1])/id);
            auto exe=dir/(std::wstring_view(id)==L"generals"?fs::path(L"generals.exe"):preparedExecutable(id));
            if(!fs::exists(exe)) continue;
            auto match=detectInstallation(exe);
            std::wcout<<id<<L" "<<(match.ready()?L"OK":match.issue)<<L'\n';
            require(match.ready() && match.id==id,"installed game check");
        }
    }
    return 0;
} catch(const winrt::hresult_error& e) {
    std::wcerr<<e.message().c_str()<<L"\n";
    return 1;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
