/**
 * Фоновая подготовка рабочей копии. Переносит только файлы локального
 * движка и его данных. Неполный результат не виден библиотеке.
 */
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>
#include <fstream>
#include <cwctype>
#include <algorithm>
#include "preparation.hpp"
#include "model_data.hpp"

namespace fs=std::filesystem;
namespace {
using namespace winrt;
using rse::CopyProgress;

void checkCancel(const CopyProgress& progress) {
    if(progress.cancel.load()) throw hresult_canceled();
}
DWORD CALLBACK report(LARGE_INTEGER,LARGE_INTEGER current,LARGE_INTEGER,LARGE_INTEGER,DWORD,
                      DWORD,HANDLE,HANDLE,LPVOID raw) {
    auto& state=*static_cast<std::pair<CopyProgress*,unsigned long long>*>(raw);
    state.first->done=state.second+current.QuadPart;
    return state.first->cancel.load()?PROGRESS_CANCEL:PROGRESS_CONTINUE;
}

std::wstring lower(const fs::path& path) {
    auto result=path.wstring();
    for(auto& c:result) c=static_cast<wchar_t>(towlower(c));
    return result;
}

bool include(const fs::path& relative,std::wstring_view id,bool directory) {
    const auto name=lower(relative.filename());
    if(directory) {
        if(name==L"save" || name==L"saves" || name==L"savegames" || name==L"gamesave" ||
           name==L"scrnshot" || name==L"screenshots" || name.starts_with(L".")) return false;
        if(relative.has_parent_path()) return true;
        if(id==L"quake3" || id==L"quake2") {
            if(name==L"rsemesh" || name==L"rsehd" || name==L"rseworld") return true;
            return id==L"quake3"?name==L"baseq3":name==L"baseq2" || name==L"misc";
        }
        for(auto known:{L"data",L"mss",L"baseq3",L"baseq2",L"id1",L"system",L"systemlocalized",
                        L"textures",L"maps",L"sounds",L"music",L"movies",L"missions",L"shaders",
                        L"soundfonts",L"fm_banks",L"gdi",L"nod",L"misc"})
            if(name==known) return true;
        return false;
    }
    const auto ext=lower(relative.extension());
    if(name.starts_with(L".") || name==L"dbghelp.dll" || name==L"rse-keys.txt" || name==L"rseinput.cfg" ||
       name==L"rsevideo.cfg" || name==L"rse-frame.bmp" || name==L"rse-camera.generated" ||
       name==L"rse_projection.shader" || name==L"user.rse-original.ini" ||
       ext==L".sys" || ext==L".vxd" || ext==L".log" || ext==L".csv" || ext==L".tmp" ||
       ext==L".sav" || ext==L".bak" || ext==L".rse-original") return false;
    if(relative.has_parent_path() && lower(*relative.begin()).starts_with(L"rse"))
        return (ext==L".pk3" || ext==L".pkz") && name.starts_with(L"rse-");
    if(id==L"quake3" && lower(*relative.begin())==L"baseq3")
        return ext==L".pk3" || ext==L".dm_68";
    if(relative.has_parent_path()) return true;
    if(name==lower(rse::preparedExecutable(id))) return true;
    // Старые сборки GLQuake содержат несовместимый драйвер 3Dfx.
    if(id==L"quake" && name==L"opengl32.dll") return false;
    if(id==L"quake3") return false;
    if(id==L"emperor" && name==L"game.exe") return true;
    if((id==L"generals" || id==L"zero") && name==L"generals.exe") return true;
    for(const auto& pair:rse::gameModules(id)) if(name==pair.second) return false;
    for(auto allowed:{L".dll",L".big",L".dat",L".ini",L".cfg",L".mix",L".wad",L".pak",L".pk3",
                      L".pkz",L".tga",L".bmp",L".map",L".lcf",L".acm",L".m3d",L".asi",L".mss"})
        if(ext==allowed) return true;
    return false;
}

void copyOne(const fs::path& src,const fs::path& dest,CopyProgress& progress) {
    checkCancel(progress);
    fs::create_directories(dest.parent_path());
    std::pair<CopyProgress*,unsigned long long> state{&progress,progress.done.load()};
    if(!CopyFileExW(src.c_str(),dest.c_str(),report,&state,nullptr,COPY_FILE_FAIL_IF_EXISTS)) {
        checkCancel(progress);
        throw_last_error();
    }
    if(fs::file_size(src)!=fs::file_size(dest)) throw hresult_error(E_FAIL,L"Source changed during preparation.");
    const auto attr=GetFileAttributesW(dest.c_str());
    if(attr&FILE_ATTRIBUTE_READONLY) check_bool(SetFileAttributesW(dest.c_str(),attr&~FILE_ATTRIBUTE_READONLY));
    progress.done=state.second+fs::file_size(dest);
}

// Связи создаются только внутри новой копии. Исходная игра не разделяет
// с ней ни одного изменяемого файла, даже если оба каталога находятся на NTFS.
void combinePacks(const fs::path& stage,bool md3) {
    const auto ext=md3?L".pk3":L".pkz";
    const fs::path files[]={stage/L"rsemesh"/(std::wstring(L"rse-models")+ext),
                            stage/L"rsehd"/(std::wstring(L"rse-textures")+ext),
                            stage/L"rseworld"/(std::wstring(L"rse-world")+ext)};
    for(unsigned mask:{3u,5u,6u,7u}) {
        bool ready=true;
        for(unsigned i=0;i<3;++i)
            if((mask&(1u<<i)) && !fs::is_regular_file(files[i])) ready=false;
        if(!ready) continue;
        const auto folder=stage/rse::packFolder((mask&1)!=0,(mask&2)!=0,(mask&4)!=0);
        fs::create_directories(folder);
        if(GetFileAttributesW(folder.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)
            throw hresult_invalid_argument(L"Linked pack folder not supported.");
        for(unsigned i=0;i<3;++i) if(mask&(1u<<i)) {
            std::error_code ec;
            auto dest=folder/files[i].filename();
            if(fs::exists(dest)) continue;
            fs::create_hard_link(files[i],dest,ec);
            if(ec) fs::copy_file(files[i],dest);
        }
    }
}

void initialize(const rse::Installation& input,const fs::path& stage,const fs::path& modules) {
    if(input.id==L"ut99") {
        auto system=stage/L"System";
        if(!fs::exists(system/L"User.ini")) fs::copy_file(system/L"DefUser.ini",system/L"User.ini");
        if(!fs::exists(system/L"UnrealTournament.ini"))
            fs::copy_file(system/L"Default.ini",system/L"UnrealTournament.ini");
    }
    rse::deployModules(input.id,modules,stage);
    const auto selected=input.id==L"quake"?rse::preparedExecutable(input.id):input.exe.lexically_relative(input.source);
    auto checked=rse::detectInstallation(stage/selected);
    if(!checked.ready() || checked.id!=input.id)
        throw hresult_error(E_FAIL,L"Prepared copy did not pass the game file check.");
    std::ofstream marker(stage/L".rse-source",std::ios::binary);
    marker<<to_string(input.exe.wstring());
    marker.close();
    if(!marker) throw hresult_error(E_FAIL,L"Could not record the original game path.");
}
}

void rse::prepareModels(const fs::path& folder,bool md3,CopyProgress& progress) {
    checkCancel(progress);
    progress.buildingModels=true;
    if(GetFileAttributesW(folder.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)
        throw hresult_invalid_argument(L"Linked game folder not supported.");
    progress.models=mesh::buildPack(folder,md3,progress.cancel);
    checkCancel(progress);
    combinePacks(folder,md3);
}

void rse::prepareInstallation(const Installation& input,const fs::path& data,
                              const fs::path& modules,CopyProgress& progress) {
    checkCancel(progress);
    const auto fresh=detectInstallation(input.exe);
    if(!fresh.ready() || fresh.id!=input.id || fresh.source!=input.source)
        throw hresult_invalid_argument(L"Game files have changed. Select the game again.");
    const auto target=data/input.id;
    if(fs::exists(target)) {
        if(sameInstallation(target,input.exe) && fs::is_regular_file(target/preparedExecutable(input.id))) return;
        throw hresult_error(E_FAIL,L"An existing game folder was preserved. You can launch the original.");
    }
    const auto source=fs::canonical(input.source);
    if(source==source.root_path()) throw hresult_invalid_argument(L"Choose a game in its own folder.");
    for(auto p=fs::weakly_canonical(data);!p.empty() && p!=p.root_path();p=p.parent_path())
        if(!_wcsicmp(p.c_str(),source.c_str())) throw hresult_invalid_argument(L"Keep RSE outside the game folder.");

    std::vector<fs::path> files;
    unsigned long long total=0;
    for(fs::recursive_directory_iterator it(source),end;it!=end;++it) {
        checkCancel(progress);
        const auto rel=it->path().lexically_relative(source);
        const auto flags=GetFileAttributesW(it->path().c_str());
        if(flags==INVALID_FILE_ATTRIBUTES) throw_last_error();
        if((flags&FILE_ATTRIBUTE_REPARSE_POINT) || !include(rel,input.id,it->is_directory())) {
            it.disable_recursion_pending();
            continue;
        }
        if(!it->is_regular_file()) continue;
        total+=it->file_size();
        files.push_back(rel);
    }
    // Zero Hour использует общие архивы базовой игры, когда дополнение
    // установлено в соседней папке стандартной структуры The First Decade.
    std::vector<std::pair<fs::path,fs::path>> shared;
    if(input.id==L"zero") {
        const auto base=source.parent_path()/L"Command and Conquer Generals";
        if(fs::is_regular_file(base/L"INI.big")) {
            for(auto key:{L"Textures",L"Terrain",L"W3D",L"Audio",L"AudioEnglish",L"Speech",L"SpeechEnglish"}) {
                auto name=std::wstring(key)+L".big";
                auto dest=L"zzRSE_"+name;
                if(fs::exists(source/dest) || !fs::is_regular_file(base/name)) continue;
                total+=fs::file_size(base/name);
                shared.emplace_back(base/name,dest);
            }
        }
    }
    progress.total=total;
    fs::create_directories(data);
    if(fs::space(data).available<total+16*1024*1024)
        throw hresult_error(E_FAIL,L"Not enough space for the game copy. The original is available.");
    GUID guid{};
    check_hresult(CoCreateGuid(&guid));
    const auto stage=data/(L".prepare-"+std::wstring(to_hstring(guid)));
    if(!fs::create_directory(stage)) throw hresult_error(E_FAIL,L"Cannot create the staging folder.");
    try {
        for(const auto& file:files) copyOne(source/file,stage/file,progress);
        for(const auto& [from,to]:shared) copyOne(from,stage/to,progress);
        initialize(input,stage,modules);
        if(input.id==L"quake2" || input.id==L"quake3") {
            // Сглаживание необязательно. Повреждённая модель не должна
            // блокировать импорт оригинальной игры.
            try { prepareModels(stage,input.id==L"quake3",progress); }
            catch(const hresult_canceled&) { throw; }
            catch(const std::invalid_argument&) { OutputDebugStringW(L"RSE: unsupported model or archive.\n"); }
            catch(const fs::filesystem_error&) { OutputDebugStringW(L"RSE: model pack file unavailable.\n"); }
            catch(const hresult_error& error) { OutputDebugStringW(error.message().c_str()); }
        }
        checkCancel(progress);
        check_bool(MoveFileExW(stage.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH));
    } catch(...) {
        // Только созданный этим вызовом временный каталог с уникальным именем.
        std::error_code ec;
        fs::remove_all(stage,ec);
        if(ec) OutputDebugStringW(L"RSE: incomplete import directory retained.\n");
        throw;
    }
}
