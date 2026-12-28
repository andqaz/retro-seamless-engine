/**
 * Кэширует перестроенные сетки до смены карты. При исчерпании бюджета
 * или неподдерживаемой разметке отдаёт клиенту исходную модель.
 */
#pragma once
#include "arc_mesh.hpp"
#include <memory>
namespace rse::arc {
struct Slot {
    std::array<unsigned char,76> signature{};
    std::unique_ptr<MeshCopy> copy;
};
inline thread_local std::unordered_map<void*,Slot> slots;
inline thread_local size_t reserved{};
inline thread_local MeshCopy* current{};
/// Сбрасывает владение при переинициализации видеоклиента.
inline void reset(){current=nullptr;slots.clear();reserved=0;}
/// Возвращает стабильный адрес до выгрузки ресурсов карты.
inline void* adapt(void* model,float strength){
    current=nullptr;
    if(!model || strength<=0)return model;
    auto src=static_cast<unsigned char*>(model);
    if(std::memcmp(src,"IDST\x0a\0\0\0",8))return model;
    unsigned length;
    std::memcpy(&length,src+72,4);
    if(length<244 || length>8000000)return model;
    try{
        auto& slot=slots[model];
        if(!std::memcmp(slot.signature.data(),src,76)){
            current=slot.copy.get();
            return current?current->bytes():model;
        }
        if(slot.copy)reserved-=slot.copy->storage();
        slot.copy.reset();
        std::memcpy(slot.signature.data(),src,76);
        if(reserved+length>64000000)return model;
        auto mesh=std::make_unique<MeshCopy>();
        auto added=mesh->build(src,length,std::min(1.f,strength*1.6f));
        if(!added || reserved+mesh->storage()>64000000)return model;
        reserved+=mesh->storage();
        slot.copy=std::move(mesh);
        rse::mode("ArcVertices",added,length,S_OK);
        current=slot.copy.get();
        return current->bytes();
    }catch(const std::exception&){
        rse::mode("ArcInvalid",length,0,E_FAIL);
        return model;
    }
}
}
