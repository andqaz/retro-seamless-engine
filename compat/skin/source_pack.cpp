/**
 * Подготовка изолированного мода Source из локальных архивов VPK.
 * В каталог результата попадают согласованные MDL/VVD/VTX, описание мода
 * и отчёт. Исходные архивы открываются только для чтения.
 */
#define NOMINMAX
#include <windows.h>
#include "catalog.hpp"
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>

namespace rse::skin {
namespace {
Bytes loadPart(const Asset& part) {
    check(part.size && part.size<=64u*1024*1024);
    Bytes data(size_t(part.size));
    std::ifstream file(part.source,std::ios::binary);
    check(bool(file.seekg(part.offset).read(reinterpret_cast<char*>(data.data()),part.size)));
    return data;
}

bool validPath(const fs::path& path) {
    if(path.is_absolute() || !path.generic_string().starts_with("models/")) return false;
    for(auto& item:path) {
        auto name=item.string();
        auto device=name.substr(0,name.find('.'));
        for(auto& c:device)if(c>='A' && c<='Z')c=char(c+32);
        if(device=="nul" || device=="aux" || device=="prn" || device=="con" ||
           (device.size()==4 && (device.starts_with("com") || device.starts_with("lpt"))))return false;
        if(name.empty() || name=="." || name==".." || name.back()=='.' || name.back()==' ' ||
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ._-")!=name.npos)
            return false;
    }
    return true;
}

void indexPack(const fs::path& path,Catalog& assets) {
    auto header=loadPart({path,0,12});
    check(read<unsigned>(header,0)==0x55aa1234);
    const auto version=read<unsigned>(header,4),size=read<unsigned>(header,8);
    check(version==1 || version==2);
    const unsigned start=version==1?12:28;
    auto bytes=loadPart({path,start,size});
    size_t pos=0;
    auto token=[&](){
        auto begin=pos;
        while(pos<size && bytes[pos]) ++pos;
        check(pos<size && pos-begin<1024);
        return std::string(reinterpret_cast<const char*>(bytes.data()+begin),pos++-begin);
    };
    const auto prefix=path.stem().wstring();
    for(auto ext=token();!ext.empty();ext=token()) {
        for(auto folder=token();!folder.empty();folder=token()) {
            for(auto name=token();!name.empty();name=token()) {
                auto entry=slice(bytes,pos,18);
                unsigned pre=read<uint16_t>(entry,4),chunk=read<uint16_t>(entry,6);
                check(read<uint16_t>(entry,16)==65535);
                pos+=18+pre;
                check(pos<=size);
                if(pre || (ext!="mdl" && ext!="vvd" && ext!="vtx")) continue;
                if(!folder.starts_with("models") || (ext=="vtx" && !name.ends_with(".dx90"))) continue;
                const auto relative=fs::path(folder)/(name+"."+ext);
                if(!validPath(relative)) continue;
                Asset asset{path,read<unsigned>(entry,8),read<unsigned>(entry,12)};
                if(chunk==0x7fff) asset.offset+=start+size;
                else {
                    std::wostringstream id;
                    id<<std::setfill(L'0')<<std::setw(3)<<chunk;
                    asset.source=path.parent_path()/(prefix.substr(0,prefix.size()-3)+id.str()+L".vpk");
                }
                check(assets.size()<100000);
                assets.emplace(relative,asset);
            }
        }
    }
}

// Source перечисляет главы в файловой системе MOD и загружает язык из resource.
// Конфигурация переносится только при создании нового профиля, без чужих autoexec.
void copyMenu(const fs::path& base,const fs::path& stage) {
    for(const auto& folder:{"cfg","resource"}) {
        if(!fs::is_directory(base/folder)) continue;
        check(fs::canonical(base/folder).parent_path()==base);
        fs::create_directory(stage/folder);
        for(auto& item:fs::directory_iterator(base/folder)) {
            auto& path=item.path();
            if(!item.is_regular_file() || item.is_symlink())continue;
            auto stem=path.stem().wstring();
            bool chapter=stem.starts_with(L"chapter") && stem.size()>7 &&
                stem.find_first_not_of(L"0123456789",7)==stem.npos;
            bool config=path.extension()==".cfg" && (chapter || stem==L"config");
            bool language=path.extension()==".txt" && stem.starts_with(base.filename().wstring()+L"_");
            if((path.parent_path().filename()=="cfg"?config:language) && item.file_size()<8u*1024*1024)
                fs::copy_file(path,stage/folder/path.filename());
        }
    }
}

// Старый профиль остаётся доступен для отката. Копируем только игровые
// сохранения в новый каталог до его публикации, без команд и сторонних модов.
void carrySaves(const fs::path& target,const fs::path& stage) {
    fs::create_directories(stage/"save");
    if(target.parent_path().filename()!="4-dense")return;
    auto old=target.parent_path().parent_path()/"4"/target.filename();
    if(!fs::is_regular_file(old/"rse-ready.txt") || !fs::is_directory(old/"save"))return;
    check(fs::canonical(old/"save")==fs::canonical(target.parent_path().parent_path())/"4"/target.filename()/"save");
    for(auto& file:fs::directory_iterator(old/"save")) {
        if(file.is_symlink() || !file.is_regular_file())continue;
        auto ext=file.path().extension();
        if(ext==".sav" || ext==".kv" || ext==".tga" || ext==".hl1" || ext==".hl2" || ext==".hl3")
            fs::copy_file(file.path(),stage/"save"/file.path().filename());
    }
}

std::string modInfo(const fs::path& folder) {
    auto file=folder/"gameinfo.txt";
    check(fs::file_size(file)<256*1024);
    std::ifstream stream(file);
    std::string info((std::istreambuf_iterator<char>(stream)),{});
    auto start=info.find("SearchPaths");
    check(start!=info.npos && info.find("singleplayer_only")!=info.npos);
    auto brace=info.find('{',start);
    check(brace!=info.npos);
    info.insert(brace+1,"\n\t\t\tgame+mod\t\t|gameinfo_path|.\n");
    return info;
}
}

namespace {
// Переключаем только собственную строку путей. Сохраняем все изменения
// пользователя, а также один и тот же каталог сохранений в обоих режимах.
std::string worldPath(std::string info,const fs::path& folder) {
    constexpr std::string_view marker="// RSE world";
    auto pos=info.find(marker);
    if(pos!=info.npos) {
        auto start=info.rfind('\n',pos),end=info.find('\n',pos);
        check(start!=info.npos && end!=info.npos &&
            info.substr(start+1,pos-start-1).starts_with("\t\t\tgame\t\t|gameinfo_path|rse-world-"));
        info.erase(start+1,end-start);
    }
    if(!folder.empty()) {
        auto anchor=info.find("|gameinfo_path|.",info.find("SearchPaths"));
        check(anchor!=info.npos);
        auto end=info.find('\n',anchor);
        check(end!=info.npos);
        info.insert(end+1,"\t\t\tgame\t\t|gameinfo_path|"+folder.string()+"/\t// RSE world\n");
    }
    return info;
}

void switchLighting(const fs::path& base,const fs::path& target,bool enabled) {
    auto config=target/"gameinfo.txt";
    check(!fs::is_symlink(config) && fs::file_size(config)<256*1024);
    std::ifstream input(config,std::ios::binary);
    check(input.good());
    std::string previous((std::istreambuf_iterator<char>(input)),{});
    input.close();
    auto updated=worldPath(previous,enabled?sourceLighting(base,target):fs::path{});
    if(updated==previous)return;
    auto temp=target/(L"gameinfo-"+std::to_wstring(GetCurrentProcessId())+L".tmp");
    auto file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(file!=INVALID_HANDLE_VALUE);
    DWORD wrote{};
    bool ok=WriteFile(file,updated.data(),DWORD(updated.size()),&wrote,nullptr) && wrote==updated.size();
    CloseHandle(file);
    if(!ok || !MoveFileExW(temp.c_str(),config.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        throw std::runtime_error("Cannot update Source lighting path");
    }
}
}

/// Читает одно дерево ресурсов движка. Отказывается перезаписывать неподтверждённый каталог.
int prepareSource(const fs::path& source,const fs::path& target,int level,bool lighting) {
    check(level>=1 && level<=4);
    qualityLevel=level;
    const auto base=fs::canonical(source);
    auto info=modInfo(base);
    uint64_t stamp=14695981039346656037ull;
    auto hash=[&](std::wstring_view text){for(auto c:text)stamp=(stamp^c)*1099511628211ull;};
    hash(L"source-menu-1");hash(base.wstring());hash(std::to_wstring(level));
    std::vector<fs::path> archives;
    for(auto& file:fs::directory_iterator(base))
        if(file.is_regular_file() && file.path().extension()==".vpk")archives.push_back(file.path());
    std::sort(archives.begin(),archives.end());
    for(auto& archive:archives) {
        check(!fs::is_symlink(archive));
        hash(archive.filename().wstring());
        hash(std::to_wstring(fs::file_size(archive)));
        hash(std::to_wstring(fs::last_write_time(archive).time_since_epoch().count()));
    }
    // При наличии поставляемого HD-пакета читаем все три потока из одной версии.
    const auto hd=base.parent_path()/(base.filename().wstring()+L"_hd")/
        (base.filename().wstring()+L"_hd_pak_dir.vpk");
    const bool useHD=level==4 && fs::is_regular_file(hd) &&
        info.find(base.filename().string()+"_hd/")!=info.npos;
    if(useHD) {
        check(!fs::is_symlink(hd) && fs::canonical(hd).parent_path().parent_path()==base.parent_path());
        auto pos=info.find("|gameinfo_path|.",info.find("SearchPaths"));
        check(pos!=info.npos);
        info.insert(info.find('\n',pos),"\n\t\t\tgame\t\t"+base.filename().string()+"_hd/"+base.filename().string()+"_hd_pak.vpk");
        hash(std::to_wstring(fs::last_write_time(hd).time_since_epoch().count()));
    }
    if(level==4)hash(L"source-dense-1");
    if(fs::exists(target)) {
        uint64_t old{};unsigned count{};
        check(bool(std::ifstream(target/"rse-ready.txt")>>old>>count) && stamp==old && count);
        check(fs::is_regular_file(target/"gameinfo.txt") && fs::is_regular_file(target/"rse-models.tsv"));
        std::ifstream records(target/"rse-models.tsv");
        unsigned found=0;
        for(std::string row;std::getline(records,row);)if(row.starts_with("processed\t")) {
            auto file=fs::path(row.substr(10,row.find('\t',10)-10));
            check(validPath(file) && file.extension()==".vvd" && fs::is_regular_file(target/file));
            if(level==4 && (useHD || !row.ends_with("\t0"))) {
                check(fs::is_regular_file(target/fs::path(file).replace_extension(".mdl")));
                check(fs::is_regular_file(target/fs::path(file).replace_extension(".dx90.vtx")));
            }
            ++found;
        }
        check(found==count);
        switchLighting(base,target,lighting);
        std::cout<<"Cache hit\n";
        return 0;
    }
    Catalog assets;
    if(useHD)indexPack(hd,assets);
    for(auto& archive:archives)if(archive.filename().wstring().ends_with(L"_dir.vpk"))indexPack(archive,assets);
    auto stage=target;
    stage+=L".stage-"+std::to_wstring(GetCurrentProcessId());
    check(fs::create_directories(stage));
    try {
        copyMenu(base,stage);
        carrySaves(target,stage);
        std::ofstream report(stage/"rse-models.tsv");
        report.exceptions(std::ios::failbit|std::ios::badbit);
        report<<"status\tfile\tmoved\tadded\n";
        unsigned total=0,changed=0,unsupported=0;
        for(const auto& [relative,entry]:assets) {
            if(relative.extension()!=".vvd") continue;
            ++total;
            const auto mdl=assets.find(fs::path(relative).replace_extension(".mdl"));
            const auto vtx=assets.find(fs::path(relative).replace_extension(".dx90.vtx"));
            if(mdl==assets.end() || vtx==assets.end()){++unsupported;continue;}
            Bytes data,header,indices;
            unsigned added=0;
            unsigned moved{};
            try {
                data=loadPart(entry);
                header=loadPart(mdl->second);
                indices=loadPart(vtx->second);
                moved=smoothSource(header,indices,data,level);
                if(level==4 && moved) {
                    auto h=header,x=indices,v=data;
                    try {
                        added=densifySource(h,x,v);
                        if(added) {
                            auto verify=v;
                            smoothSource(h,x,verify,level);
                            header.swap(h);indices.swap(x);data.swap(v);
                        }
                    } catch(const std::invalid_argument&) {
                        // Неподдерживаемое разбиение сохраняет исходную топологию.
                        added=0;
                    }
                }
            } catch(const std::invalid_argument&) {
                report<<"unsupported\t"<<relative.generic_string()<<"\t0\n";
                ++unsupported;continue;
            }
            if(!moved) continue;
            auto dest=stage/relative;
            fs::create_directories(dest.parent_path());
            if(useHD || added) {
                auto write=[&](const fs::path& path,const Bytes& content) {
                    std::ofstream stream(stage/path,std::ios::binary);
                    stream.exceptions(std::ios::failbit|std::ios::badbit);
                    stream.write(reinterpret_cast<const char*>(content.data()),content.size());
                    stream.close();
                };
                write(mdl->first,header);
                write(vtx->first,indices);
            }
            std::ofstream out(dest,std::ios::binary);
            out.exceptions(std::ios::failbit|std::ios::badbit);
            out.write(reinterpret_cast<const char*>(data.data()),data.size());
            out.close();
            report<<"processed\t"<<relative.generic_string()<<'\t'<<moved<<'\t'<<added<<'\n';
            ++changed;
        }
        report.close();
        std::cout<<changed<<"/"<<total<<" processed, "<<unsupported<<" unsupported\n";
        check(changed>0);
        std::ofstream config(stage/"gameinfo.txt"),receipt(stage/"rse-ready.txt");
        config<<worldPath(info,lighting?sourceLighting(base,stage):fs::path{});
        receipt<<stamp<<" "<<changed<<" "<<total<<" "<<unsupported<<"\n";
        config.close();receipt.close();
        check(bool(config) && bool(receipt));
        fs::rename(stage,target);
        return 0;
    } catch(...) {
        std::error_code ec;
        fs::remove_all(stage,ec);
        throw;
    }
}
}
