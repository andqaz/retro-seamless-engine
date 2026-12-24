/**
 * Формирует из архивов подготовленной игры автономный пакет света.
 * Для Ironwail хранит только QLIT, для Yamagi и Arena — карты с новыми RGB.
 * Запись ведётся в отдельную папку, принадлежащую RSE.
 */
#pragma once
#include <map>
#include "convert.hpp"
#include "../launcher/model_zip.hpp"

namespace rse::bsp {
/// Пакет PAK содержит только цветные слои с проверенными именами.
inline Bytes litPack(const std::map<std::string,Bytes>& files) {
    Bytes data={'P','A','C','K',0,0,0,0,0,0,0,0},directory;
    for(auto& [name,light]:files){
        auto lit=name.substr(0,name.size()-4)+".lit";
        check(lit.size()<56 && data.size()+light.size()<=(128u<<20));
        size_t pos=directory.size();
        directory.resize(pos+56);
        std::copy(lit.begin(),lit.end(),directory.begin()+pos);
        mesh::append(directory,unsigned(data.size()));
        mesh::append(directory,unsigned(light.size()));
        mesh::extend(data,light);
    }
    unsigned fields[]={unsigned(data.size()),unsigned(directory.size())};
    std::memcpy(data.data()+4,fields,sizeof fields);
    mesh::extend(data,directory);
    return data;
}
}