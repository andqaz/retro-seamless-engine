/**
 * Повторное использование временной модели между позами GoldSrc.
 * При смене модели копирует префикс Studio, затем восстанавливает только
 * области, затронутые предыдущей позой. Буфер принадлежит потоку отрисовки.
 */
#pragma once
#include <array>
#include <cstring>
#include <vector>

namespace rse::studio {
/// Журнал изменённых диапазонов для пары из исходной модели и рабочего буфера.
/// Один экземпляр используют только в течение жизни кеша текущей карты.
struct PoseCache {
    struct Range {unsigned offset,bytes;};
    std::array<Range,100> dirty{}; // До 64 оболочек RSEF и 12 троек диапазонов ладони, пальцев и нормалей.
    unsigned used{};
    const unsigned char* source{};
    const unsigned char* buffer{};

    /// Восстанавливает поверхности при первом изменении в новой позе.
    /// При другой модели, длине или таблице полное копирование обязательно.
    void begin(const unsigned char* src,unsigned prefix,unsigned table,
               std::vector<unsigned char>& copy){
        unsigned count{};
        std::memcpy(&count,src+180,4);
        if(source!=src || buffer!=copy.data() || copy.size()!=prefix ||
           count>(prefix-table)/80 || std::memcmp(src,copy.data(),244) ||
           std::memcmp(src+table,copy.data()+table,count*80)){
            copy.assign(src,src+prefix);
            source=src;
            buffer=copy.data();
        }else{
            for(unsigned i=0;i<used;++i){
                const auto area=dirty[i];
                std::memcpy(copy.data()+area.offset,src+area.offset,area.bytes);
            }
        }
        used=0;
    }

    /// Сохраняет диапазон после проверки вызывающим кодом границ Studio.
    void mark(unsigned offset,unsigned bytes){
        if(used<dirty.size())dirty[used++]={offset,bytes};
        else source=nullptr;
    }
};
}
