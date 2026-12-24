/**
 * Читает записи моделей и карт из PAK и PK3, без извлечения путей на диск.
 * Собирает пакет ZIP без сжатия в каталоге подготовленной игры. Сначала
 * записывает временный файл, затем публикует его без замены чужого пакета.
 */
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>
#include "model_zip.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <fstream>
#include <map>
#include "../bsp/package.hpp"
#include <string>

namespace rse::mesh {
namespace fs=std::filesystem;
namespace {
using Models=std::map<std::string,Bytes>;
constexpr size_t maxModel=16u<<20;
constexpr size_t maxPack=128u<<20;

void cancelled(const std::atomic<bool>& stop) {
    if(stop.load()) throw winrt::hresult_canceled();
}

struct Reader {
    std::ifstream file;
    uint64_t size;
    explicit Reader(const fs::path& path):file(path,std::ios::binary),size(fs::file_size(path)) {
        check(file.good() && size<=UINT32_MAX);
    }
    Bytes block(uint64_t offset,size_t length) {
        check(offset<=size && length<=size-offset && length<=64u<<20);
        Bytes out(length);
        file.seekg(offset);
        if(length) file.read(reinterpret_cast<char*>(out.data()),length);
        check(file.good());
        return out;
    }
};

std::string entryName(View bytes,bool md3,bool maps) {
    if(bytes.size()>192) return {};
    std::string name;
    for(auto c:bytes) {
        if(!c && !md3) break;
        if(c>='A' && c<='Z') c+=32;
        if(!(c>='a' && c<='z') && !(c>='0' && c<='9') && c!='/' && c!='_' && c!='-' && c!='.') return {};
        name+=static_cast<char>(c);
    }
    if(maps)return name.starts_with("maps/") && name.ends_with(".bsp") && name.size()>9 && name.size()<56 &&
        name.find("..")==name.npos && name.find('/',5)==name.npos?name:std::string{};
    if(!name.starts_with("models/") || name.find("..")!=std::string::npos ||
       name.find("/./")!=std::string::npos || name.find("//")!=std::string::npos || std::count(name.begin(),name.end(),'/')!=3) return {};
    if(md3) {
        if(name.starts_with("models/players/") && (name.ends_with("/head.md3") ||
           name.ends_with("/upper.md3") || name.ends_with("/lower.md3"))) return name;
    } else if(name.ends_with("/tris.md2") && (name.starts_with("models/monsters/") ||
              name.starts_with("models/weapons/v_"))) return name;
    return {};
}

void readZip(Reader& src,Models& models,size_t& total,const std::atomic<bool>& stop,bool maps=false) {
    auto tail=src.block(src.size-std::min<uint64_t>(src.size,65557),size_t(std::min<uint64_t>(src.size,65557)));
    check(tail.size()>=22);
    size_t end=tail.size()-22;
    while(read<unsigned>(tail,end)!=0x06054b50 || end+22+read<uint16_t>(tail,end+20)!=tail.size()) {
        check(end>0);
        --end;
    }
    check(read<unsigned>(tail,end+4)==0);
    unsigned count=read<uint16_t>(tail,end+10);
    auto directory=src.block(read<unsigned>(tail,end+16),read<unsigned>(tail,end+12));
    size_t pos=0;
    for(unsigned i=0;i<count;++i) {
        cancelled(stop);
        auto head=slice(directory,pos,46);
        check(read<unsigned>(head,0)==0x02014b50);
        auto length=read<uint16_t>(head,28);
        auto raw=slice(directory,pos+46,length);
        auto name=entryName(raw,true,maps);
        pos+=46+length+read<uint16_t>(head,30)+read<uint16_t>(head,32);
        check(pos<=directory.size());
        if(name.empty()) continue;
        unsigned size=read<unsigned>(head,24),compressed=read<unsigned>(head,20);
        auto method=read<uint16_t>(head,10);
        check(size && size<=maxModel && compressed<=(20u<<20) && !(read<uint16_t>(head,8)&1));
        check((method==0 || method==8) && (total+=size)<=maxPack);
        size_t at=read<unsigned>(head,42);
        auto local=src.block(at,30);
        check(read<unsigned>(local,0)==0x04034b50 && read<uint16_t>(local,8)==method &&
              read<uint16_t>(local,26)==length);
        auto localName=src.block(at+30,length);
        check(std::equal(raw.begin(),raw.end(),localName.begin()));
        auto data=src.block(at+30+length+read<uint16_t>(local,28),compressed);
        if(method==8) data=inflate(data,size);
        check(data.size()==size && checksum(data)==read<unsigned>(head,16));
        models[name]=std::move(data);
    }
}

void readPak(Reader& src,Models& models,const std::atomic<bool>& stop,bool maps=false) {
    auto header=src.block(0,12);
    auto size=read<unsigned>(header,8);
    check(read<unsigned>(header,0)==0x4b434150 && size%64==0 && size<=4u<<20);
    auto directory=src.block(read<unsigned>(header,4),size);
    size_t total=0;
    for(size_t pos=0;pos<size;pos+=64) {
        cancelled(stop);
        auto name=entryName(slice(directory,pos,56),false,maps);
        if(name.empty()) continue;
        auto bytes=read<unsigned>(directory,pos+60);
        check(bytes && bytes<=maxModel && (total+=bytes)<=maxPack);
        models[name]=src.block(read<unsigned>(directory,pos+56),bytes);
    }
}

std::vector<Vec> normals(const fs::path& path) {
    Reader renderer(path);
    auto data=renderer.block(0,size_t(renderer.size));
    constexpr Vec start{-.525731f,0,.850651f};
    auto key=reinterpret_cast<const unsigned char*>(&start);
    auto found=std::search(data.begin(),data.end(),key,key+sizeof(start));
    size_t offset=found-data.begin();
    std::vector<Vec> result;
    for(unsigned i=0;i<162;++i) {
        auto v=read<Vec>(data,offset+sizeof(Vec)*i);
        check(std::abs(v.x*v.x+v.y*v.y+v.z*v.z-1.f)<.0001f);
        for(auto old:result) check(old.x!=v.x || old.y!=v.y || old.z!=v.z);
        result.push_back(v);
    }
    return result;
}

struct Zip : ModelZip {
    void publish(const fs::path& path,const std::atomic<bool>& stop,bool zip=true) {
        if(zip)finish();
        fs::create_directories(path.parent_path());
        check(!(GetFileAttributesW(path.parent_path().c_str())&FILE_ATTRIBUTE_REPARSE_POINT));
        GUID guid{};
        winrt::check_hresult(CoCreateGuid(&guid));
        auto temp=path.parent_path()/winrt::to_hstring(guid).c_str();
        auto raw=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(raw==INVALID_HANDLE_VALUE) winrt::throw_last_error();
        winrt::handle handle(raw);
        try {
            DWORD done{};
            winrt::check_bool(WriteFile(handle.get(),data.data(),DWORD(data.size()),&done,nullptr));
            check(done==data.size());
            handle.close();
            cancelled(stop);
            winrt::check_bool(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH));
        } catch(...) {
            handle.close();
            if(!DeleteFileW(temp.c_str())) OutputDebugStringW(L"RSE: could not remove temporary model pack");
            throw;
        }
    }
};
}

unsigned buildPack(const fs::path& folder,bool md3,const std::atomic<bool>& cancel) {
    cancelled(cancel);
    const auto output=folder/L"rsemesh"/(md3?L"rse-models.pk3":L"rse-models.pkz");
    if(fs::exists(output)) return 0;
    Models models;
    std::vector<Vec> table;
    if(md3) {
        size_t total=0;
        for(int i=0;i<=8;++i) {
            auto path=folder/L"baseq3"/(L"pak"+std::to_wstring(i)+L".pk3");
            if(!fs::exists(path)) continue;
            Reader src(path);
            readZip(src,models,total,cancel);
        }
    } else {
        Reader src(folder/L"baseq2/pak0.pak");
        readPak(src,models,cancel);
        if(!models.empty()) table=normals(folder/L"ref_gl3.dll");
    }
    Zip zip;
    for(auto& [name,data]:models) {
        cancelled(cancel);
        auto converted=md3?convertMD3(data,name.ends_with("/head.md3")):convertMD2(data,table);
        if(!converted.empty()) zip.add(name,converted);
    }
    if(zip.count) zip.publish(output,cancel);
    return zip.count;
}

/// Создаёт пакет один раз для данной версии архивов. Ошибки карты не портят остальные уровни.
void buildLighting(const fs::path& folder,int version,const fs::path& target) {
    const bool arena=version==46;
    const auto base=folder/(arena?L"baseq3":version==29?L"id1":L"baseq2");
    Models maps;
    std::atomic<bool> stop{false};
    for(int i=0;i<10;++i){
        auto path=base/(L"pak"+std::to_wstring(i)+(arena?L".pk3":L".pak"));
        if(!fs::is_regular_file(path))continue;
        Reader archive(path);
        size_t total=0;
        if(arena)readZip(archive,maps,total,stop,true);
        else readPak(archive,maps,stop,true);
        size_t unique=0;
        for(const auto& entry:maps)unique+=entry.second.size();
        check(unique<=maxPack);
    }
    Zip pack;
    for(auto it=maps.begin();it!=maps.end();){
        Bytes result;
        try {
            auto& data=it->second;
            check(read<int>(data,version==29?0:4)==version);
            result=bsp::convert(data);
        } catch(const std::invalid_argument&){
            OutputDebugStringA(("RSE: skipped BSP "+it->first+"\n").c_str());
        }
        if(result.empty()){it=maps.erase(it);continue;}
        if(version!=29)pack.add(it->first,result);
        it->second=version==29?std::move(result):Bytes{};
        ++it;
    }
    check(!maps.empty());
    if(version==29)pack.data=bsp::litPack(maps);
    pack.publish(target,stop,version!=29);
}
}
