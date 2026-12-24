/**
 * Проверяет файловые транзакции RSE на изолированной копии профилей.
 * Не меняет исходный settings.json и не запускает пользовательские игры.
 */
#define NOMINMAX
#include "../launcher/library.hpp"
#include "../launcher/graphics_presets.hpp"
#include "../launcher/frame_inputs.hpp"
#include "../launcher/profile_archive.hpp"
#include <winrt/base.h>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;
namespace {
void require(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}
std::string read(const fs::path& file) {
    std::ifstream stream(file,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream),{});
}
void rejected(auto action,const char* reason) {
    try { action(); } catch(const winrt::hresult_error&) { return; }
    throw std::runtime_error(reason);
}
/// Переносим снимок настроек на другой диск без исходных файлов игры и картинок.
void testSharing(const fs::path& root) {
    fs::create_directories(root);
    fs::create_directories(root/L"original/valve");
    fs::create_directories(root/L"moved/valve");
    std::ofstream(root/L"original/valve/liblist.gam")<<"test";
    std::ofstream(root/L"moved/valve/liblist.gam")<<"test";
    auto first=root/L"original/hl.exe",second=root/L"moved/hl.exe",art=root/L"banner.png",file=root/L"shared.rseprofile";
    std::ofstream(first)<<"old";
    std::ofstream(second)<<"new";
    fs::copy_file(L"RSE.png",art);
    GameLibrary source(root/L"one");
    auto id=source.addGame(first);
    source.librarySort=3;
    source.librarySources=6;
    source.importSources=5;
    source.importSort=4;
    source.games[id].officialModels=true;
    source.games[id].light=57;
    source.games[id].layout().modern=true;
    source.games[id].network.server=L"private.example";
    source.games[id].name=L"Example";
    source.games[id].artStory=L"Описание из каталога";
    source.setArtwork(id,true,art);
    source.setArtwork(id,false,art);
    fs::remove(art);
    source.exportGame(id,file);
    GameLibrary saved(root/L"one");
    require(saved.librarySort==3 && saved.librarySources==6 && saved.importSources==5 &&
            saved.importSort==4,"library filters round trip");
    auto bytes=read(file);
    require(bytes.starts_with("PK") && bytes.find("hl.exe")==std::string::npos &&
        bytes.find("private.example")==std::string::npos,"private data");
    GameLibrary target(root/L"two");
    auto imported=target.importGame(file,second);
    auto count=target.games.size();
    require(target.importGame(file,second)==imported && target.games.size()==count,"duplicate import");
    GameLibrary restored(root/L"two");
    auto& game=restored.games.at(imported);
    require(game.artStory==source.games[id].artStory,"artwork description round trip");
    require(game.officialModels,"official models preference");
    require(game.light==57 && game.executable==second && game.layout().modern && game.name==L"Example","settings");
    require(read(restored.artwork(imported))==read(L"RSE.png") &&
        read(restored.artwork(imported,true))==read(L"RSE.png"),"artwork");
    bytes[45]^=1;
    std::ofstream(file,std::ios::binary).write(bytes.data(),bytes.size());
    bool failed=false;
    try {target.importGame(file,second);}catch(const std::invalid_argument&) {failed=true;}
    require(failed && target.games.size()==count,"damaged ZIP rejected");
    std::cout<<"Portable profile: settings, both images, relink, privacy and CRC passed\n";
}
void testLocations(const fs::path& root) {
    fs::create_directory(root);
    auto first=root/L"private-name.exe";
    auto other=root/L"second.exe";
    std::ofstream(first)<<"A";
    std::ofstream(other)<<"B";
    GameLibrary library(root);
    auto id=library.addGame(first);
    library.addGame(other);
    library.games[id].name=L"Hidden title";
    library.games[id].network.server=L"secret.example";
    library.games[id].light=42;
    library.lastGame=library.games[id].selectionKey();
    library.games.front().current=1;
    library.games.front().detail=47;
    rse::applyQuality(library.games.front(),rse::Quality::Maximum);
    library.save();
    const auto scene=library.comparisons(id)/L"Gameplay 01/before.png";
    fs::create_directories(scene.parent_path());
    std::ofstream(scene)<<"test";
    auto moved=root/L"Новый путь.exe";
    fs::rename(first,moved);
    require(!library.installed(id),"missing executable");
    rejected([&]{library.relocate(id,other);},"duplicate target");
    rejected([&]{library.relocate(id,first);},"missing target");
    library.relocate(id,moved);
    GameLibrary restored(root);
    require(restored.lastGame==restored.games[id].selectionKey() && !restored.lastGame.empty(),"last card");
    require(restored.games.front().current==1 && restored.games.front().quality==rse::Quality::Maximum,
            "active layout and graphics preset");
    rse::applyQuality(restored.games.front(),rse::Quality::Custom);
    require(restored.games.front().detail==47,"manual settings");
    require(restored.installed(id) && restored.artwork(id)==scene &&
            restored.games[id].name==L"Hidden title" && restored.games[id].light==42,"relinked game");
    auto modeLog=root/L"rse-mode.log";
    std::ofstream(modeLog)<<"GeometryDepth 1600 x 900 hr=00000000\n";
    const auto offset=fs::file_size(modeLog);
    std::ofstream(modeLog,std::ios::app)<<"GeometryDepth 0 x 0 hr=00000001\n"
        <<"EnhanceGL 1280 x 720 hr=00000000\nTemporalGL 1280 x 720 hr=00000000\n";
    auto inputs=rse::readFrameInputs(modeLog,offset);
    require(inputs.color && !inputs.depth && !inputs.motion &&
            std::wstring_view(inputs.mode)==L"Temporal","ignore previous session and failed depth");
    auto report=read(restored.diagnostics(id));
    require(report.find("frameInputs")!=std::string::npos && report.find("filesPresent")!=std::string::npos &&
            report.find("Hidden title")==std::string::npos && report.find("secret.example")==std::string::npos &&
            report.find(".exe")==std::string::npos,"diagnostic privacy");
    std::ofstream(first)<<"another";
    auto replacement=restored.addGame(first);
    require(restored.comparisons(replacement)!=restored.comparisons(id),"reused path");
    restored.save();
    auto next=root/L"next.exe";
    std::ofstream(next)<<"C";
    rejected([&]{library.relocate(id,next);},"stale relocation");
    require(library.games[id].executable==moved,"rollback after write failure");
    rejected([&]{library.removeGame(id);},"stale removal");
    require(library.lastGame==library.games[id].selectionKey(),"removal rollback");
    const auto steam=restored.addGame(root,false,70);
    restored.lastGame=restored.games[steam].selectionKey();
    restored.removeGame(id);
    GameLibrary afterLocal(root);
    require(afterLocal.games.back().steamId==70 && afterLocal.lastGame==L"steam-70","keep Steam selection");
    afterLocal.removeGame(steam-1);
    GameLibrary afterSteam(root);
    require(afterSteam.lastGame.empty() && afterSteam.games.size()==steam-1,"remove Steam profile");
    require(fs::exists(moved) && fs::exists(scene) && fs::exists(other),"keep game files and captures");
    std::cout<<"Locations: moved EXE, gallery, collisions, stale write and private report passed\n";
}
/// Проверяет повторное открытие всех настроек карточки без изменения основной библиотеки.
void testCardSettings(const fs::path& root) {
    GameLibrary original(root);
    require(original.autoUpdate,"default update checks");
    original.autoUpdate=false;
    original.paneWidth=324;
    for(auto& game:original.games) {
        game.displayFormat=L"16:9";
        game.displaySize={1920,1080};
        if(rse::controlsMode(game)) game.screenMode=rse::ScreenMode::Windowed;
        game.fps=75;
        game.trace=game.optimize=false;
        game.current=1;
        game.layout().sensitivity=116;
        game.layout().look=137;
        game.layout().deadzone=23;
        game.network.adapter=L"test-adapter";
        game.network.server=L"localhost";
        game.network.port=28001;
        game.network.join=true;
        game.fullPeriod=true;
        game.comparisonPair=L"Gameplay 02";
        game.recordingName=L"trial.csv";
        game.comparisonPosition=37;
        game.detail=14;
        rse::applyQuality(game,rse::Quality::Maximum);
        rse::applyQuality(game,rse::Quality::Custom);
        game.enhance=game.split=game.smooth=game.effects=true;
        game.smoothModels=game.hdTextures=game.worldTextures=game.meshSupport();
        game.filter=3;
        game.reconstruction=2;
        game.light=31;
        game.surface=24;
        game.glow=40;
        game.atmosphere=67;
        game.geometry=22;
        game.color=19;
        game.edges=32;
        game.recovery=21;
        rse::trackQuality(game);
    }
    original.save();
    GameLibrary loaded(root);
    require(!loaded.autoUpdate,"update opt-out reload");
    require(loaded.profileNotice.empty() && loaded.paneWidth==324,"settings and pane width reload");
    for(size_t i=0;i<loaded.games.size();++i) {
        auto& a=original.games[i];
        auto& b=loaded.games[i];
        require(a==b && a.quality==b.quality && a.manual==b.manual,"visual settings");
        require(b.displayFormat==a.displayFormat && b.displaySize.width==1920 && b.displaySize.height==1080 &&
            b.screenMode==a.screenMode && b.fps==75 && !b.trace && !b.optimize,"display settings");
        require(b.current==1 && b.layout().sensitivity==116 && b.layout().look==137 &&
            b.layout().deadzone==23,"controller settings");
        require(b.network.adapter==a.network.adapter && b.network.server==a.network.server &&
            b.network.join && b.network.port==28001,"network settings");
        require(b.fullPeriod && b.comparisonPair==a.comparisonPair && b.comparisonPosition==37 &&
            b.recordingName==a.recordingName,"card view settings");
    }
}
void testHistory(const fs::path& root) {
    auto data=root/L"user-data/compat";
    fs::create_directories(data);
    auto file=data/L"settings.json";
    auto history=data/L"profile-backups";
    const std::string old=R"({"theme":2,"localGames":[{"path":"Z:\\Offline\\Example.exe","title":"Игра"}]})";
    std::ofstream(file,std::ios::binary)<<old;
    GameLibrary first(root),second(root);
    require(first.games.back().name==L"Игра" && first.theme==2,"legacy offline");
    first.theme=1;
    first.save();
    require(first.backups().size()==1 && read(history/first.backups().front())==old,"migration");
    auto current=read(file);
    rejected([&]{second.save();},"stale write");
    require(read(file)==current,"stale modification");
    first.backupProfiles();
    auto manual=first.backups().front();
    for(int i=0;i<15;++i) {
        first.games.back().fps=61+i;
        first.save();
    }
    require(first.backups().size()==12 && fs::exists(history/manual),"rotation");
    first.restoreProfiles(manual);
    require(first.games.back().fps==30 && first.theme==1,"live restore");
    GameLibrary reopened(root);
    require(reopened.games.back().fps==30 && reopened.theme==1,"disk restore");
    require(reopened.backups().front().ends_with(L"before-restore.json"),"rollback copy");
    rejected([&]{reopened.restoreProfiles(L"../settings.json");},"unsafe path");
    std::ofstream(history/L"zz-invalid.json")<<"{";
    rejected([&]{reopened.restoreProfiles(L"zz-invalid.json");},"invalid backup");
    require(read(file)==current,"invalid restore modified file");
    winrt::file_handle lock(CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                                       OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    require(bool(lock),"test lock");
    reopened.theme=0;
    rejected([&]{reopened.save();},"locked target");
    lock.close();
    require(read(file)==current,"failed publish modified file");
    std::ofstream(file)<<"{oops";
    GameLibrary recovered(root);
    require(recovered.theme==1 && !recovered.profileNotice.empty() && read(file)==current,"recovery");
    bool preserved=false;
    for(const auto& item:fs::directory_iterator(history))
        if(item.path().wstring().ends_with(L" damaged.json") && read(item.path())=="{oops") preserved=true;
    require(preserved,"damaged file lost");
    const std::string newer=R"({"schemaVersion":99,"localGames":[]})";
    std::ofstream(file)<<newer;
    GameLibrary future(root);
    rejected([&]{future.save();},"future schema");
    require(read(file)==newer,"future overwritten");
}
}

int main() try {
    winrt::init_apartment();
    const auto root=fs::absolute(L"storage-test-"+std::to_wstring(GetCurrentProcessId()));
    require(fs::create_directory(root),"isolated directory");
    testHistory(root/L"Профили 1");
    testLocations(root/L"Paths");
    testCardSettings(root/L"Card");
    testSharing(root/L"Sharing");
    {
        auto path=root/L"Portable";
        GameLibrary created(path);
        created.theme=2;
        created.save();
        auto settings=path/L"user-data/compat/settings.json";
        std::ofstream(settings)<<"{";
        std::ofstream(settings.parent_path()/L".rse-interrupted.tmp")<<"incomplete";
        GameLibrary again(path);
        require(again.theme==2 && !again.profileNotice.empty(),"first save recovery");
        auto lockFile=settings.parent_path()/L"settings.lock";
        winrt::file_handle lock(CreateFileW(lockFile.c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
                                           FILE_FLAG_DELETE_ON_CLOSE,nullptr));
        require(bool(lock),"test writer");
        again.theme=0;
        rejected([&]{again.save();},"writer isolation");
        lock.close();
        auto moved=root/L"Перенос";
        fs::rename(path,moved);
        GameLibrary relocated(moved);
        require(relocated.theme==2 && !relocated.backups().empty(),"portable folder move");
    }
    auto copy=root/L"copy";
    auto data=copy/L"user-data/compat";
    fs::create_directories(data);
    auto file=data/L"settings.json";
    std::ofstream(file)<<"{";
    GameLibrary broken(copy);
    rejected([&]{broken.save();},"empty overwrite");
    require(read(file)=="{","failed recovery");
    const auto source=fs::absolute(L"../../user-data/compat/settings.json");
    if(fs::exists(source)) {
        fs::copy_file(source,file,fs::copy_options::overwrite_existing);
        GameLibrary library(copy);
        require(library.profileNotice.empty(),"current user data rejected");
        library.save();
        GameLibrary restored(copy);
        require(restored.profileNotice.empty() && restored.games.size()==library.games.size(),"current round trip");
        const auto firstSave=read(file);
        restored.save();
        require(firstSave==read(file),"profile values changed after reopen");
        std::cout<<"Round trip on copy: "<<restored.games.size()<<" profiles\n";
    }
    fs::remove_all(root);
    std::cout<<"Migration, conflict, rotation, restore, invalid JSON, locked file and newer schema passed\n";
    return 0;
} catch(const winrt::hresult_error& error) {
    std::wcerr<<error.message().c_str()<<L"\n";
    return 1;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
