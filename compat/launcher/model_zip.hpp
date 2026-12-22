/**
 * Общая запись ZIP без сжатия для пакетов лаунчера и автономного RSESkin.
 * Принимает только уже проверенные имена, публикацией файла управляет вызывающий код.
 */
#pragma once
#include "model_data.hpp"

namespace rse::mesh {
/// Вычисляет контрольную сумму распакованных данных записи ZIP.
inline uint32_t checksum(View bytes) {
    static const auto table=[]{
        std::array<uint32_t,256> result{};
        for(unsigned i=0;i<256;++i) {
            auto value=i;
            for(unsigned bit=0;bit<8;++bit) value=(value>>1)^((value&1)?0xedb88320u:0);
            result[i]=value;
        }
        return result;
    }();
    uint32_t crc=~0u;
    for(auto b:bytes) crc=table[(crc^b)&255]^(crc>>8);
    return ~crc;
}

/// Накапливает ограниченный пакет моделей в памяти до публикации.
struct ModelZip {
    Bytes data,directory;
    unsigned count{};
    /// Добавляет одну модель. При превышении лимита отклоняет весь пакет.
    void add(const std::string& name,View bytes) {
        check(data.size()+bytes.size()<=(128u<<20) && count<4096 && name.size()<=65535);
        const unsigned offset=unsigned(data.size()),crc=checksum(bytes);
        for(bool central:{false,true}) {
            auto& target=central?directory:data;
            append(target,central?0x02014b50u:0x04034b50u);
            if(central) append(target,uint16_t(20));
            append(target,uint16_t(20));
            append(target,0u);
            append(target,0x00210000u);
            append(target,crc);
            append(target,unsigned(bytes.size()));
            append(target,unsigned(bytes.size()));
            append(target,uint16_t(name.size()));
            append(target,uint16_t(0));
            if(central) {
                append(target,0u);
                append(target,uint16_t(0));
                append(target,0u);
                append(target,offset);
            }
            target.insert(target.end(),name.begin(),name.end());
        }
        extend(data,bytes);
        ++count;
    }
    /// Завершает сборку центрального каталога. Вызывается один раз перед записью.
    void finish() {
        auto start=unsigned(data.size());
        extend(data,directory);
        append(data,0x06054b50u);
        append(data,0u);
        append(data,uint16_t(count));
        append(data,uint16_t(count));
        append(data,unsigned(directory.size()));
        append(data,start);
        append(data,uint16_t(0));
    }
};
}
