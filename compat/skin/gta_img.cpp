/**
 * Чтение каталогов IMG v1 с DIR и v2 VER2. Размер DFF берётся из
 * заголовка Clump. Остаток сектора и соседние записи не перезаписываются.
 */
#include "legacy.hpp"
#include <fstream>
#include <set>
namespace rse::skin {
void indexImg(View bytes,const fs::path& file,const fs::path& relative,Catalog& files) {
    const bool embedded=read<unsigned>(bytes,0)==0x32524556;
    Bytes storage;
    View directory;
    if(embedded)directory=slice(bytes,8,32ull*read<unsigned>(bytes,4));
    else {
        auto dir=fs::path(file).replace_extension(".dir");
        if(!fs::is_regular_file(dir) || fs::is_symlink(dir))return;
        check(fs::file_size(dir)<=16u<<20);
        storage.resize(size_t(fs::file_size(dir)));
        std::ifstream input(dir,std::ios::binary);
        check(bool(input.read(reinterpret_cast<char*>(storage.data()),storage.size())));
        directory=storage;
    }
    check(directory.size()%32==0 && directory.size()<=16u<<20);
    std::map<size_t,size_t> ranges;
    Catalog pending;
    for(size_t i=0;i<directory.size();i+=32) {
        size_t offset=read<unsigned>(directory,i)*2048ull;
        size_t size=embedded?read<uint16_t>(directory,i+4):read<unsigned>(directory,i+4);
        if(embedded && read<uint16_t>(directory,i+6))size=read<uint16_t>(directory,i+6);
        if(!size)continue;
        size*=2048;
        check(!embedded || offset>=directory.size()+8);
        auto item=slice(bytes,offset,size);
        auto next=ranges.lower_bound(offset);
        check(next==ranges.end() || offset+size<=next->first);
        check(next==ranges.begin() || std::prev(next)->second<=offset);
        ranges.emplace(offset,offset+size);
        if(read<unsigned>(item,0)!=16)continue;
        size_t length=12ull+read<unsigned>(item,4);
        if(length>size || length>64u<<20)continue;
        auto name=slice(directory,i+8,24);
        auto last=std::find(name.begin(),name.end(),0);
        std::string text(name.begin(),last);
        if(text.size()<5 || _stricmp(text.c_str()+text.size()-4,".dff"))continue;
        // Числовой ключ исключает коллизии имён и выход за каталог.
        auto key=relative.parent_path()/(relative.filename().wstring()+L".rse")/(std::to_string(offset)+".dff");
        pending.emplace(key,Asset{file,offset,length});
    }
    for(auto& [key,item]:pending) {
        auto [it,ok]=files.emplace(key,item);
        if(!ok)it->second.ambiguous=true;
    }
}
}
