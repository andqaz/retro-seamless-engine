/**
 * Разбор MIX1 и несжатых скелетных объектов X-Ray через отображение только для чтения.
 * Записи без однозначного относительного имени не подменяют файлы игры.
 */
#define NOMINMAX
#include <windows.h>
#include "legacy.hpp"
#include <cctype>
#include <cstring>

namespace rse::skin {
namespace {
struct Mapping {
    HANDLE handle{};
    const uint8_t* data{};
    ~Mapping(){if(data)UnmapViewOfFile(data);if(handle)CloseHandle(handle);}
};
bool safe(std::string_view path) {
    if(path.empty() || path.size()>220 || path[0]=='/' || path.find("..")!=path.npos)return false;
    for(auto& part:fs::path(path)){
        auto leaf=part.stem().string();
        if(leaf.empty()||leaf=="."||leaf=="nul"||leaf=="aux"||leaf=="prn"||leaf=="con"||
           (leaf.size()==4 && (leaf.starts_with("com")||leaf.starts_with("lpt")) && std::isdigit((unsigned char)leaf[3])))return false;
    }
    for(unsigned char c:path)
        if(!std::isalnum(c) && c!='_' && c!='-' && c!='.' && c!='/')return false;
    return true;
}
void insert(Catalog& files,const fs::path& path,Asset item) {
    auto [it,added]=files.emplace(path,item);
    if(!added)it->second.ambiguous=true;
}
unsigned checksum(const std::string& name) {
    unsigned crc=~0u;
    for(unsigned char c:name) {
        crc^=std::toupper(c);
        for(int i=0;i<8;++i)crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return ~crc;
}
void mix(View bytes,const fs::path& file,const fs::path& dir,Catalog& files) {
    if(read<unsigned>(bytes,0)!=0x3158494d)return;
    size_t table=read<unsigned>(bytes,4),names=read<unsigned>(bytes,8);
    auto n=read<unsigned>(bytes,table);
    check(n<=250000 && table+4+12ull*n<=names && read<unsigned>(bytes,names)==n);
    std::map<unsigned,Asset> entries;
    for(unsigned i=0;i<n;++i) {
        size_t at=table+4+12*i;
        auto offset=read<unsigned>(bytes,at+4),size=read<unsigned>(bytes,at+8);
        check(offset+uint64_t(size)<=table);
        auto [it,unique]=entries.emplace(read<unsigned>(bytes,at),Asset{file,offset,size});
        if(!unique)it->second.ambiguous=true;
    }
    names+=4;
    for(unsigned i=0;i<n;++i) {
        auto size=read<uint8_t>(bytes,names++);
        auto value=slice(bytes,names,size);
        names+=size;
        if(!size || value.back()!=0)continue;
        std::string name(reinterpret_cast<const char*>(value.data()),size-1);
        for(char& c:name)c=char(std::tolower((unsigned char)c));
        if(!safe(name)||name.find('/')!=name.npos||!name.ends_with(".w3d"))continue;
        auto it=entries.find(checksum(name));
        if(it!=entries.end())insert(files,dir/name,it->second);
    }
}
void xrayDb(View b,const fs::path& file,Catalog& files,unsigned& missing) {
    constexpr uint8_t signature[]={1,0,0,0,44,0,0,0,4};
    for(size_t p=0;p+64<b.size();) {
        auto found=static_cast<const uint8_t*>(std::memchr(b.data()+p,1,b.size()-p-64));
        if(!found)break;
        auto start=size_t(found-b.data());
        p=start+1;
        if(std::memcmp(found,signature,sizeof(signature)) || (found[9]!=3 && found[9]!=10))continue;
        size_t at=start;
        std::string name;
        bool children=false;
        while(at+8<=b.size() && at-start<(64u<<20)) {
            auto tag=read<unsigned>(b,at),size=read<unsigned>(b,at+4);
            if(!tag || tag>26 || (tag==1 && at!=start) || size>64u<<20 || at+8+size>b.size())break;
            if(tag==9)children=true;
            if(tag==18 && size<4096) {
                for(auto c:slice(b,at+8,size)) {
                    if(!c)break;
                    name+=c=='\\'?'/':char(std::tolower(c));
                }
            }
            at+=8+size;
        }
        if(!children)continue;
        p=at;
        auto marker=name.rfind("/objects/");
        if(marker!=name.npos)name.erase(0,marker+9);
        if(!safe(name)||!name.ends_with(".object")||name.find('/')==name.npos){++missing;continue;}
        name.replace(name.size()-7,7,".ogf");
        insert(files,fs::path("gamedata/meshes")/name,{file,start,at-start});
    }
}
}
void indexArchive(const fs::path& file,const fs::path& relative,Catalog& files,unsigned& unresolved) {
    auto size=fs::file_size(file);
    if(size<16 || size>UINT32_MAX)return;
    auto input=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(input==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot open archive");
    Mapping map;
    map.handle=CreateFileMappingW(input,nullptr,PAGE_READONLY,0,0,nullptr);
    CloseHandle(input);
    if(!map.handle)throw std::runtime_error("Cannot map archive");
    map.data=static_cast<const uint8_t*>(MapViewOfFile(map.handle,FILE_MAP_READ,0,0,0));
    if(!map.data)throw std::runtime_error("Cannot read archive");
    View bytes(map.data,size_t(size));
    if(relative.extension()==".img"){indexImg(bytes,file,relative,files);return;}
    if(indexContainer(bytes,file,relative.parent_path(),files))return;
    if(relative.extension()==".rez"){indexRez(bytes,file,relative,files);return;}
    if(relative.extension()==".dat"||relative.extension()==".mix")
        mix(bytes,file,relative.parent_path(),files);
    else if(relative.filename().wstring().starts_with(L"gamedata.db"))xrayDb(bytes,file,files,unresolved);
}
}
