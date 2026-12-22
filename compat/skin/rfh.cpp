/**
 * Пересобирает пару RFH/RFD в изолированной копии. Имена из индекса
 * не используются как пути на диске. Неизвестные записи копируются как есть.
 */
#include "catalog.hpp"
#include <fstream>
#include <bit>

namespace rse::skin {
namespace {
unsigned checksum(View bytes) {
    unsigned a=1,b=0;
    for(auto v:bytes){a=(a+v)%65521;b=(b+a)%65521;}
    return _byteswap_ulong((b<<16)|a);
}
// Блоки DEFLATE без сжатия позволяют загружать подготовленную сетку без декодирования кодов.
Bytes store(View bytes) {
    Bytes out;
    append(out,unsigned(bytes.size()));
    append(out,uint16_t(0x0178));
    auto left=bytes;
    while(!left.empty()){
        auto n=uint16_t(std::min<size_t>(65535,left.size()));
        out.push_back(n==left.size()?1:0);
        append(out,n);
        append(out,uint16_t(~n));
        extend(out,left.first(n));
        left=left.subspan(n);
    }
    append(out,checksum(bytes));
    return out;
}
Bytes load(const fs::path& path) {
    auto size=fs::file_size(path);
    check(size && size<=512ull<<20);
    Bytes bytes(size,0);
    std::ifstream in(path,std::ios::binary);
    check(bool(in.read(reinterpret_cast<char*>(bytes.data()),size)));
    return bytes;
}
void save(const fs::path& path,View bytes) {
    std::ofstream out(path,std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    check(out.flush().good());
}
}
bool rebuildPair(const fs::path& header,const fs::path& input,const fs::path& dest,std::ostream& log) {
    auto index=load(header),data=load(input);
    Bytes output;
    unsigned changed=0;
    for(size_t p=0;p<index.size();) {
        auto len=read<unsigned>(index,p);
        auto codec=read<unsigned>(index,p+8);
        auto size=read<unsigned>(index,p+12),raw=read<unsigned>(index,p+16);
        auto block=slice(data,read<unsigned>(index,p+20),size);
        auto key=slice(index,p+24,len);
        check(len>1 && len<=1024 && !key.back());
        std::string name(reinterpret_cast<const char*>(key.data()),len-1);
        check(name.find_first_of("\r\n\t")==name.npos);
        field(index,p+20,output.size());
        bool model=_stricmp(fs::path(name).extension().string().c_str(),".xbf")==0;
        bool texture=_stricmp(fs::path(name).extension().string().c_str(),".tga")==0;
        Bytes packed;
        if(codec==2 && (model || texture) && raw && raw<=16u<<20 && size>=10) {
            check(read<unsigned>(block,0)==raw);
            auto original=inflate(slice(block,6,size-10),raw);
            check(checksum(original)==read<unsigned>(block,size-4));
            size_t before=0,after=0,moved=0;
            bool modified=false;
            try {
                if(model) {
                    Report report;
                    auto result=xbf(original,report);
                    for(auto& r:report) {
                        before+=r.before.faces.size();after+=r.after.mesh.faces.size();moved+=r.after.moved;
                    }
                    modified=result!=original;
                    if(modified)packed=store(result);
                } else if(enhanceMaterial(original)){
                    modified=true;
                    packed=store(original);
                }
                log<<(modified?"enhanced":"kept");
            } catch(const std::invalid_argument&){log<<"unsupported";}
              catch(const std::out_of_range&){log<<"unsupported";}
            log<<'\t'<<name<<'\t'<<before<<'\t'<<after<<'\t'<<moved<<'\n';
        }
        if(!packed.empty()){
            field(index,p+12,packed.size());
            field(index,p+16,read<unsigned>(packed,0));
            block=packed;
            ++changed;
        }
        check(output.size()+block.size()<=768ull<<20);
        extend(output,block);
        p+=24+len;
    }
    if(!changed)return false;
    fs::create_directories(dest.parent_path());
    save(dest,index);
    save(fs::path(dest).replace_extension(".rfd"),output);
    return true;
}
}
