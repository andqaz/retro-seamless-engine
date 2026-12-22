/**
 * Подготовка освещения Source для отдельных файлов уровней.
 * Читает незапакованные потоки света и данные сцены, публикует переопределения
 * LMP в частном каталоге профиля. Исходные BSP и сохранения не изменяет.
 */
#include "catalog.hpp"
#include <fstream>
#include <iostream>

namespace rse::skin {
namespace {
constexpr size_t headerBytes=1036,revisionAt=1032,maxLump=64u<<20;
struct Lump { unsigned offset,id,version,length,revision; };
static_assert(sizeof(Lump)==20);

/// Применяет одну монотонную кривую ко всему уровню. Одинаковое исходное
/// освещение на соседних гранях даёт одинаковый результат без швов и дрожания.
bool relight(Bytes& bytes) {
    bool changed=false;
    for(size_t i=0;i<bytes.size();i+=4) {
        int exp=read<int8_t>(bytes,i+3);
        unsigned peak=std::max({bytes[i],bytes[i+1],bytes[i+2]});
        if(!peak || exp< -36 || exp>24)continue;
        float lum=(.2126f*bytes[i]+.7152f*bytes[i+1]+.0722f*bytes[i+2])/255.f;
        float energy=std::ldexp(lum,exp);
        // Не поднимаем чёрный и не разгоняем уже яркие излучатели.
        float gain=.55f+.67f*energy/(energy+.40f);
        gain=1.f+(gain-1.f)/(1.f+.18f*energy);
        if(energy<.012f)gain=.76f+(gain-.76f)*(energy/.012f);
        // Храним исходный цвет и подбираем общий показатель степени
        // до квантования, чтобы светлые каналы не упирались в 255.
        int shift=0;
        while(peak*gain>255.f){gain*=.5f;++shift;}
        while(peak*gain<127.5f){gain*=2.f;--shift;}
        for(unsigned k=0;k<3;++k) {
            auto v=uint8_t(std::round(bytes[i+k]*gain));
            changed|=v!=bytes[i+k];
            bytes[i+k]=v;
        }
        bytes[i+3]=uint8_t(exp+shift);
    }
    return changed;
}

unsigned convert(const fs::path& map,const fs::path& output) {
    std::ifstream input(map,std::ios::binary);
    Bytes header(headerBytes);
    if(!input.read(reinterpret_cast<char*>(header.data()),headerBytes))return 0;
    auto version=read<unsigned>(header,4);
    if(read<unsigned>(header,0)!=0x50534256 || version<19 || version>21)return 0;
    auto prefix=map.stem().wstring()+L"_l_";
    // Не подменяем существующие поправки карты, пронумерованные самим движком.
    if(fs::exists(map.parent_path()/(prefix+L"0.lmp")))return 0;
    unsigned number=0;
    auto publish=[&](unsigned id, const Bytes& data) {
        auto size=static_cast<unsigned>(data.size());
        Lump lump{sizeof(Lump),id,read<unsigned>(header,16+16*id),size,read<unsigned>(header,revisionAt)};
        std::ofstream out(output/(prefix+std::to_wstring(number++)+L".lmp"),std::ios::binary);
        out.exceptions(std::ios::badbit|std::ios::failbit);
        out.write(reinterpret_cast<const char*>(&lump),sizeof(lump));
        out.write(reinterpret_cast<const char*>(data.data()),size);
        out.close();
    };
    for(unsigned id:{8u,53u}) {
        const auto at=8+16*id;
        auto offset=read<unsigned>(header,at),size=read<unsigned>(header,at+4);
        if(!size || size%4 || size>maxLump || offset<headerBytes ||
           offset+uint64_t(size)>fs::file_size(map) || read<unsigned>(header,at+12))continue;
        Bytes data(size);
        check(bool(input.seekg(offset).read(reinterpret_cast<char*>(data.data()),size)));
        if(relight(data))publish(id,data);
    }
    if(number) {
        auto entities=shadowEntities(input,header,fs::file_size(map));
        if(!entities.empty())publish(0,entities);
    }
    return number;
}
}

fs::path sourceLighting(const fs::path& base,const fs::path& target) {
    auto maps=base/"maps";
    if(!fs::is_directory(maps) || fs::canonical(maps).parent_path()!=base)return {};
    std::vector<fs::path> input;
    for(auto& item:fs::directory_iterator(maps)) {
        if(!item.is_regular_file() || item.is_symlink() || item.path().extension()!=".bsp")continue;
        auto name=item.path().stem().wstring();
        if(name.starts_with(L"background") || name.find_first_not_of(
            L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=name.npos)continue;
        input.push_back(item.path());
    }
    std::sort(input.begin(),input.end());
    uint64_t hash=14695981039346656037ull;
    auto fold=[&](uint64_t x){hash=(hash^x)*1099511628211ull;};
    for(auto& map:input) {
        for(auto c:map.filename().wstring())fold(c);
        fold(fs::file_size(map));
        fold(fs::last_write_time(map).time_since_epoch().count());
        fold(fs::exists(maps/(map.stem().wstring()+L"_l_0.lmp")));
    }
    auto folder=fs::path(L"rse-world-2-"+std::to_wstring(hash));
    auto dest=target/folder;
    unsigned files=0;
    if(fs::exists(dest)) {
        check(fs::canonical(dest).parent_path()==fs::canonical(target));
        check(bool(std::ifstream(dest/"count.txt")>>files));
        unsigned found=0;
        for(auto& entry:fs::directory_iterator(dest/"maps"))
            if(entry.is_regular_file() && entry.path().extension()==".lmp" && entry.file_size()>20)++found;
        check(files==found);
    } else {
        auto stage=dest;
        stage+=L".pending";
        check(fs::create_directory(stage));
        try {
            check(fs::create_directory(stage/"maps"));
            for(auto& map:input)files+=convert(map,stage/"maps");
            std::ofstream count(stage/"count.txt");
            count<<files;
            count.close();
            check(bool(count));
            fs::rename(stage,dest);
        } catch(...) {
            std::error_code ec;
            fs::remove_all(stage,ec);
            throw;
        }
    }
    std::cout<<files<<" lighting layers\n";
    return files?folder:fs::path{};
}
}
