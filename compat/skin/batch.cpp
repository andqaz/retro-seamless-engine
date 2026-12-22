/**
 * Пакетная обработка моделей в изолированном каталоге. Собирает инвентарь
 * до записи, разрешает приоритет локальных файлов и публикует отчёт последним.
 */
#define NOMINMAX
#include <windows.h>
#include "legacy.hpp"
#include "../launcher/model_zip.hpp"
#include <fstream>
#include <iostream>
#include <cwctype>
#include <set>

namespace rse::skin {
thread_local int qualityLevel=3;
namespace {
struct Inventory {
    std::map<fs::path,fs::path> files;
    std::vector<fs::path> archives;
    Catalog loose;
    uint64_t hash=14695981039346656037ull;
    void add(std::wstring_view value) {
        for(auto ch:value)hash=(hash^ch)*1099511628211ull;
    }
};
fs::path lower(const fs::path& path) {
    auto s=path.wstring();
    for(auto& c:s)c=wchar_t(std::towlower(c));
    return fs::path(s).generic_wstring();
}
void scan(Inventory& inv,const fs::path& base,const fs::path& tree,bool gold) {
    for(fs::recursive_directory_iterator it(tree),end;it!=end;++it) {
        auto file=it->path();
        auto rel=lower(file.lexically_relative(base));
        auto ext=rel.extension();
        if((GetFileAttributesW(file.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)!=0){
            it.disable_recursion_pending();
            continue;
        }
        if(it->is_directory()) {
            if(rel.filename().wstring().starts_with(L"rse_geo") || rel=="redistinstallers" ||
               rel=="leveleditor" || rel=="renegadefds")it.disable_recursion_pending();
            continue;
        }
        if(!it->is_regular_file())continue;
        const bool map=gold && qualityLevel==4 && rel.parent_path()=="maps" && ext==".bsp";
        const bool model=map||(!gold && legacyExtension(ext) && it->file_size()<=64u<<20)||ext==".3ds"||ext==".tan"||ext==".skb"||ext==".md2"||ext==".md3"||ext==".mdl"||ext==".kfs"||ext==".w3d"||ext==".ogf";
        const bool archive=ext==".img"||ext==".viv"||ext==".big"||ext==".pkz"||ext==".pk4"||ext==".iwd"||ext==".crf"||ext==".rez"||ext==".zip"||ext==".pk3"||ext==".pak"||ext==".dat"||ext==".mix"||rel.filename().wstring().starts_with(L"gamedata.db");
        if(gold && !model && ext!=".dll" && rel!="liblist.gam")continue;
        if(model || archive || ext==".dir" || ext==".rfh" || ext==".rfd" || ext==".skd" || ext==".exe" || ext==".dll" || rel=="fsgame.ltx") {
            inv.add(rel.wstring());
            inv.add(std::to_wstring(it->file_size()));
            inv.add(std::to_wstring(it->last_write_time().time_since_epoch().count()));
        }
        check(inv.files.size()<300000);
        inv.files[rel]=file;
        if(model)inv.loose[rel]={file,0,it->file_size()};
        if(archive)inv.archives.push_back(rel);
    }
}
Bytes readAsset(const Asset& a) {
    check(a.size && a.size<=64u<<20);
    Bytes data(size_t(a.size));
    std::ifstream input(a.source,std::ios::binary);
    if(!input.seekg(a.offset).read(reinterpret_cast<char*>(data.data()),a.size))
        throw std::runtime_error("Cannot read model");
    if(a.expanded)data=inflate(data,a.expanded);
    if(a.zip)check(checksum(data)==a.crc);
    return data;
}
Bytes convert(const fs::path& rel,const Asset& a,Report& report) {
    auto input=readAsset(a);
    auto ext=rel.extension();
    if(legacyExtension(ext))return legacy(input,ext,report);
    if(ext==".3ds")return studio3ds(input,report);
    if(ext==".md3")return animatedMD3(input,report);
    if(ext==".tan" || ext==".skb")return ritual(input,report);
    if(ext==".md2" || (ext==".mdl" && read<unsigned>(input,0)==0x4f504449))return aliasModel(input,report);
    if(ext==".mdl")return studio(input,report);
    if(ext==".ogf")return xray(input,report);
    if(ext==".w3d")return westwood(input,report);
    auto skd=fs::path(a.source).replace_extension(".skd");
    check(fs::is_regular_file(skd) && !(GetFileAttributesW(skd.c_str())&FILE_ATTRIBUTE_REPARSE_POINT));
    return remedy(input,readAsset({skd,0,fs::file_size(skd)}),report);
}
void configureXray(const fs::path& input,const fs::path& dest) {
    std::ifstream in(input);
    std::ofstream out(dest);
    bool enabled=false;
    std::string line;
    while(std::getline(in,line)) {
        if(line.starts_with("$game_data$")){
            auto pos=line.find("false");
            if(pos!=line.npos)line.replace(pos,5,"true");
            enabled=true;
        }
        out<<line<<'\n';
    }
    check(enabled && in.eof() && out.flush().good());
}
}
int prepare(const fs::path& source,const fs::path& output,int quality,bool install,bool useHD) {
    check(quality>=1 && quality<=4);
    qualityLevel=quality;
    auto base=fs::canonical(source);
    auto dest=fs::weakly_canonical(output);
    bool gold=fs::exists(base/"valve/liblist.gam") && fs::exists(base/"hl.exe");
    check(base!=base.root_path() && dest!=base);
    if(useHD && !gold)throw std::invalid_argument("HD reference requires GoldSrc");
    if(!gold){
        check(lower(dest).wstring().find(lower(base).wstring()+L"/")!=0);
        if(install && !fs::exists(base/"game.rez") && !fs::exists(base/"lithtech.exe") && !fs::exists(base/"system/core.u") && !fs::exists(base/"res/obj.crf") && !fs::exists(base/"base") && !fs::exists(base/"baseef") && !fs::exists(base/"baseq2") &&
           !fs::exists(base/"id1") && !fs::exists(base/"baseq3") && !fs::exists(base/"data") && !fs::exists(base/"models") &&
           !fs::exists(base/"gamedata") && !fs::exists(base/"gamedata.db0") && !fs::exists(base/"meshes"))
            throw std::invalid_argument("Select a dedicated game folder or use --scan");
    }
    Inventory inv;
    if(quality==4)inv.add(L"circular-sections-5");
#ifdef RSE_OBJECTS
    inv.add(L"surface-classes-3");
#ifdef RSE_SCULPT
    inv.add(L"studio-detail-1");
#ifdef RSE_NEUTRAL
    inv.add(L"neutral");
#endif
#endif
#elif defined(RSE_CURVATURE)
    inv.add(L"curvature-1");
#endif
    inv.add(base.wstring());
    inv.add(std::to_wstring(quality));
    inv.add(install?L"install-1":L"scan-1");
    if(gold) {
        // Ресурсы дополнения разрешены только в явном контрольном режиме.
        inv.add(useHD?L"gold-explicit-hd":L"gold-original");
        scan(inv,base/"valve",base/"valve",true);
        if(useHD){
            const auto hd=base/"valve_hd";
            check(fs::is_directory(hd));
            scan(inv,hd,hd,true);
        }
    } else scan(inv,base,base,false);
    if(std::any_of(inv.archives.begin(),inv.archives.end(),[](const fs::path& rel){
        return rel.extension()==".big" || rel.extension()==".pk3";
    }))inv.add(L"archive-priority-1");
    if(inv.files.contains("data/3ddata0001.rfh"))inv.add(quality==4?L"xbf-motion-4":L"xbf-mask-2");
    if(std::any_of(inv.archives.begin(),inv.archives.end(),[](const fs::path& rel){
        return rel.extension()==".mix" || rel.extension()==".big";
    }))inv.add(L"w3d-subdivision-1");
    auto stamp=dest/"rse-ready.txt";
    if(fs::exists(dest)) {
        uint64_t prev{};
        auto receipt=std::ifstream(stamp);
        unsigned count{};
        if(receipt>>prev>>count && prev==inv.hash && count && fs::exists(dest/"rse-models.tsv")){
            std::ifstream report(dest/"rse-models.tsv");
            std::string line;
            unsigned found=0;
            if(install)for(std::string row;std::getline(receipt,row);) {
                if(!row.starts_with("package\t"))continue;
                fs::path pack(row.substr(8));
                check(!pack.has_root_path() && pack.filename()=="zz_rse_geometry.pk3");
                for(auto& part:pack)check(part!="..");
                check(fs::is_regular_file(dest/pack));
            }
            while(std::getline(report,line))if(line.starts_with("processed\t")){
                auto path=line.substr(10,line.find('\t',10)-10);
                check(!path.empty() && path.find("..")==path.npos && fs::path(path).is_relative());
                check(fs::is_regular_file(dest/path));
                if(fs::path(path).extension()==".rfh")
                    check(fs::is_regular_file(dest/fs::path(path).replace_extension(".rfd")));
                ++found;
            }
            check(count==found);
            std::cout<<"Cache hit\n";return 0;
        }
        throw std::runtime_error("Source changed or destination occupied. Preserve saves and move the previous copy.");
    }
    Catalog models;
    unsigned unresolved=0;
    for(auto& rel:inv.archives) {
        try{indexArchive(inv.files.at(rel),rel,models,unresolved);}
        catch(const std::invalid_argument&){++unresolved;}
    }
    for(auto& [name,a]:inv.loose)models[name]=a;
    for(auto& [rel,file]:inv.files)if(rel.extension()==".rfh" && rel.filename().wstring().starts_with(L"3ddata"))models[rel]={file};
    if(models.empty())throw std::runtime_error("No compatible assets");
    auto tmp=dest;
    tmp+=L".stage-"+std::to_wstring(GetCurrentProcessId());
    check(fs::create_directories(tmp));
    try {
        std::ofstream log(tmp/"rse-models.tsv");
        log<<"status\tfile\tbefore\tafter\tmoved\n";
        unsigned accepted=0;
        std::set<fs::path> replaced;
        std::map<fs::path,std::vector<std::pair<fs::path,Asset>>> embedded;
        std::map<fs::path,std::vector<fs::path>> packages;
        for(auto& [rel,a]:models) {
            if(rel.extension()==".rfh") {
                auto pair=fs::path(rel).replace_extension(".rfd");
                if(rebuildPair(a.source,inv.files.at(pair),tmp/rel,log)) {
                    replaced.insert(pair);
                    replaced.insert(rel);
                    log<<"processed\t"<<rel.generic_string()<<"\t0\t0\t0\n";
                    ++accepted;
                }
                continue;
            }
            if(rel.extension()==".bsp") {
                unsigned before{},after{};
                Bytes map;
                try{map=brushMap(readAsset(a),before,after);}
                catch(const std::invalid_argument&){++unresolved;}
                if(map.empty()){log<<"unchanged\t"<<rel.generic_string()<<'\n';continue;}
                fs::create_directories((tmp/rel).parent_path());
                std::ofstream out(tmp/rel,std::ios::binary);
                out.write(reinterpret_cast<const char*>(map.data()),map.size());
                check(out.flush().good());
                log<<"processed\t"<<rel.generic_string()<<'\t'<<before<<'\t'<<after<<"\t0\n";
                replaced.insert(rel);
                ++accepted;
                continue;
            }
            size_t before=0,after=0,moved=0;
            Report report;
            Bytes data;
            try {
                if(!a.ambiguous)data=convert(rel,a,report);
            } catch(const std::invalid_argument&){report.clear();}
              catch(const std::out_of_range&){report.clear();}
            if(report.empty()){
                log<<(a.ambiguous?"ambiguous":"unchanged")<<'\t'<<rel.generic_string()<<'\n';
                continue;
            }
            auto target=tmp/rel;
            fs::create_directories(target.parent_path());
            check(!fs::exists(target));
            std::ofstream out(target,std::ios::binary);
            out.write(reinterpret_cast<const char*>(data.data()),data.size());
            check(out.flush().good());
            for(auto& rec:report){
                before+=rec.before.faces.size();after+=rec.after.mesh.faces.size();moved+=rec.after.moved;
            }
            log<<"processed\t"<<rel.generic_string()<<'\t'<<before<<'\t'<<after<<'\t'<<moved<<'\n';
            if(install && (lower(a.source.extension())==".img" || lower(a.source.extension())==".rez")) {
                check(a.size==data.size());
                embedded[lower(a.source.lexically_relative(base))].emplace_back(rel,a);
            }
            if(install && a.zip && lower(a.source.extension())==".pk3")
                packages[lower(a.source.parent_path().lexically_relative(base))].push_back(rel);
            replaced.insert(rel);
            ++accepted;
        }
        log<<"unresolved\t"<<unresolved<<'\n';
        log.close();
        check(log.good());
        std::cout<<accepted<<" processed / "<<models.size()<<" candidates, "<<unresolved<<" unresolved\n";
        if(!accepted)throw std::runtime_error("No safe conversions");
        if(install)for(auto& [rel,file]:inv.files) {
            if(replaced.contains(rel))continue;
            if(gold && rel!="liblist.gam" && rel!="cl_dlls/client.dll" && rel!="dlls/hl.dll" && rel.extension()!=".mdl")continue;
            auto target=tmp/rel;
            fs::create_directories(target.parent_path());
            if(rel=="fsgame.ltx" && fs::exists(base/"bin/XR_3DA.exe"))configureXray(file,target);
            else fs::copy_file(file,target);
        }
        // Меняем только проверенные диапазоны внутри уже скопированных IMG и REZ.
        for(auto& [archive,entries]:embedded) {
            check(fs::file_size(tmp/archive)==fs::file_size(inv.files.at(archive)));
            std::fstream stream(tmp/archive,std::ios::in|std::ios::out|std::ios::binary);
            stream.exceptions(std::ios::badbit|std::ios::failbit);
            for(auto& [relative,item]:entries) {
                auto model=readAsset({tmp/relative,0,item.size});
                stream.seekp(item.offset);
                stream.write(reinterpret_cast<const char*>(model.data()),model.size());
            }
            stream.close();
        }
        // В движках id Tech 3 исходный PK3 может перекрыть распакованные модели.
        // Пакет создаётся только внутри новой копии и никогда не заменяет чужой файл.
        for(auto& [folder,paths]:packages) {
            ModelZip pack;
            for(auto& rel:paths) {
                auto file=tmp/rel;
                auto name=rel.lexically_relative(folder).generic_string();
                check(!name.empty() && !name.starts_with(".."));
                pack.add(name,readAsset({file,0,fs::file_size(file)}));
            }
            pack.finish();
            auto path=tmp/folder/"zz_rse_geometry.pk3";
            check(!fs::exists(path));
            std::ofstream zip(path,std::ios::binary);
            zip.exceptions(std::ios::failbit|std::ios::badbit);
            zip.write(reinterpret_cast<const char*>(pack.data.data()),pack.data.size());
            zip.close();
        }
        std::ofstream ready(tmp/"rse-ready.txt");
        ready<<inv.hash<<" "<<accepted<<" "<<models.size()<<" "<<unresolved<<"\n";
        for(const auto& group:packages)
            ready<<"package\t"<<(group.first/"zz_rse_geometry.pk3").generic_string()<<"\n";
        ready.close();
        check(ready.good());
        fs::rename(tmp,dest);
    } catch(...) {
        std::error_code ec;
        fs::remove_all(tmp,ec);
        if(ec)std::cerr<<"Staging cleanup failed\n";
        throw;
    }
    return 0;
}
}
