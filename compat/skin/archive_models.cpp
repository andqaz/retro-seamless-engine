/**
 * Поиск моделей в контейнерах PACK, BIG и ZIP независимо от расширения архива.
 * В общий каталог попадают только ссылки на проверенные диапазоны данных.
 * Распаковка выполняется по одной модели при обращении конвертера.
 */
#include "legacy.hpp"
#include <cctype>
#include <algorithm>
#include <cstdlib>

namespace rse::skin {
namespace {
void collect(Catalog& catalog,const fs::path& folder,View path,Asset asset,bool pak) {
    if(path.empty() || path.size()>220 || asset.size==0 || asset.size>64u<<20)return;
    std::string name;
    for(unsigned char c:path) {
        if(!c && pak)break;
        if(c=='\\')c='/';
        if(!std::isalnum(c) && c!='.' && c!='_' && c!='-' && c!='/')return;
        name+=char(std::tolower(c));
    }
    const auto ext=fs::path(name).extension();
    const bool resource=legacyExtension(ext) && (name.find('/')==name.npos ||
        name.starts_with("obj/") || name.starts_with("mesh/") || name.starts_with("cars/"));
    if(!resource && !name.starts_with("progs/") && !name.starts_with("art/w3d/") && !name.starts_with("players/") &&
       !name.starts_with("models/") && !name.starts_with("meshes/") && !name.starts_with("gamedata/meshes/"))return;
    if(!legacyExtension(ext) && !name.ends_with(".3ds") && !name.ends_with(".tan") && !name.ends_with(".skb") && !name.ends_with(".md2") && !name.ends_with(".md3") && !name.ends_with(".mdl") && !name.ends_with(".w3d") && !name.ends_with(".ogf"))return;
    if(name.find("..")!=name.npos || name.find("//")!=name.npos)return;
    auto relative=fs::path(name);
    for(const auto& part:relative) {
        auto stem=part.string();
        if(stem.empty() || stem.back()=='.')return;
        stem.resize(std::min(stem.size(),stem.find('.')));
        if(stem=="aux" || stem=="nul" || stem=="prn" || stem=="con" ||
           (stem.size()==4 && (stem.starts_with("com") || stem.starts_with("lpt"))))return;
    }
    auto [it,unique]=catalog.emplace(folder/relative,asset);
    if(!unique)it->second.ambiguous=true;
}
}

/// Индексирует незашифрованные ZIP и PACK по сигнатуре. Ошибочные границы
/// отклоняются до слияния со списком моделей остальных архивов.
bool indexContainer(View bytes,const fs::path& file,const fs::path& folder,Catalog& catalog) {
    Catalog pending;
    auto magic=read<unsigned>(bytes,0);
    if(magic==0x4b434150) {
        auto directory=slice(bytes,read<unsigned>(bytes,4),read<unsigned>(bytes,8));
        check(directory.size()%64==0 && directory.size()<=16u<<20);
        for(size_t i=0;i<directory.size();i+=64) {
            auto at=read<unsigned>(directory,i+56),n=read<unsigned>(directory,i+60);
            slice(bytes,at,n);
            collect(pending,folder,slice(directory,i,56),{file,at,n},true);
        }
    } else if(magic==0x46474942 || magic==0x34474942) {
        // BIGF/BIG4 используют старший байт первым в таблице каталога.
        auto be=[&](size_t pos){return _byteswap_ulong(read<uint32_t>(bytes,pos));};
        const size_t count=be(8),end=be(12);
        check(count<=250000 && end>=16 && end<=bytes.size() && end<=64u<<20);
        size_t pos=16;
        for(size_t i=0;i<count;++i) {
            check(pos+9<=end);
            const size_t offset=be(pos),size=be(pos+4);
            pos+=8;
            auto name=slice(bytes,pos,std::min<size_t>(end-pos,1024));
            auto length=size_t(std::find(name.begin(),name.end(),0)-name.begin());
            check(length && length<name.size());
            if(!size) {
                // В каталогах обновлений BIG пустые записи могут иметь нулевой адрес.
                pos+=length+1;
                continue;
            }
            check(offset>=end);
            slice(bytes,offset,size);
            collect(pending,folder,name.first(length),{file,offset,size},false);
            pos+=length+1;
        }
    } else if(magic==0x04034b50) {
        check(bytes.size()>=22);
        size_t end=bytes.size()-22;
        while(read<unsigned>(bytes,end)!=0x06054b50 || end+22+read<uint16_t>(bytes,end+20)!=bytes.size()) {
            check(end && bytes.size()-end<65557);
            --end;
        }
        check(read<unsigned>(bytes,end+4)==0);
        auto directory=slice(bytes,read<unsigned>(bytes,end+16),read<unsigned>(bytes,end+12));
        size_t pos=0;
        for(unsigned j=0;j<read<uint16_t>(bytes,end+10);++j) {
            auto record=slice(directory,pos,46);
            check(read<unsigned>(record,0)==0x02014b50);
            auto length=read<uint16_t>(record,28);
            auto path=slice(directory,pos+46,length);
            pos+=46+length+read<uint16_t>(record,30)+read<uint16_t>(record,32);
            auto method=read<uint16_t>(record,10);
            if((read<uint16_t>(record,8)&1) || (method!=0 && method!=8))continue;
            const size_t at=read<unsigned>(record,42);
            auto local=slice(bytes,at,30);
            check(read<unsigned>(local,0)==magic && read<uint16_t>(local,8)==method &&
                  read<uint16_t>(local,26)==length && !(read<uint16_t>(local,6)&1));
            auto original=slice(bytes,at+30,length);
            check(std::equal(path.begin(),path.end(),original.begin()));
            auto offset=at+30+length+read<uint16_t>(local,28);
            auto packed=read<unsigned>(record,20),size=read<unsigned>(record,24);
            slice(bytes,offset,packed);
            if(!size || size>64u<<20 || (!method && packed!=size))continue;
            Asset asset{file,offset,packed};
            asset.expanded=method?size:0;
            asset.zip=true;
            asset.crc=read<unsigned>(record,16);
            auto location=folder;
            if(file.extension()==".crf" || file.extension()==".CRF") {
                auto stem=file.stem().wstring();
                for(auto& c:stem)c=wchar_t(std::towlower(c));
                if(stem!=L"obj" && stem!=L"mesh")continue;
                location/=stem;
            }
            collect(pending,location,path,asset,false);
        }
    } else return false;
    for(auto& [path,item]:pending) {
        auto [it,unique]=catalog.emplace(path,item);
        if(!unique)it->second.ambiguous=true;
    }
    return true;
}
}
