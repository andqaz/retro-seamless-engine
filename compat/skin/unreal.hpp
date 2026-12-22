/**
 * Ограниченный курсор пакетов Unreal до UE3. Используется загрузчиками
 * экспортов Mesh, LodMesh и StaticMesh. Смещения в пакете абсолютные.
 */
#pragma once
#include "legacy.hpp"
namespace rse::skin {
/// Курсор привязан к концу текущего экспорта. Ошибки структуры отменяют обработку объекта.
struct UnrealCursor {
    View data;
    size_t pos;
    /// Читает одно поле и сдвигает курсор.
    template<class T> T next() {
        auto value=read<T>(data,pos);
        pos+=sizeof(T);
        return value;
    }
    /// Декодирует CompactIndex с проверкой переполнения.
    int index() {
        unsigned first=next<uint8_t>(),value=first&63;
        bool more=(first&64)!=0;
        for(unsigned shift=6;more;shift+=7) {
            unsigned c=next<uint8_t>();
            check(shift<27 || (shift==27 && c<16));
            value|=(c&127)<<shift;
            more=(c&128)!=0;
        }
        return first&128?-int(value):int(value);
    }
    /// Проверяет размер динамической таблицы до выделения памяти.
    unsigned count(unsigned limit=200000) {
        int n=index();
        check(n>=0 && unsigned(n)<=limit);
        return unsigned(n);
    }
    /// Возвращает байты поля и продвигает позицию.
    View take(size_t bytes) {
        auto result=slice(data,pos,bytes);
        pos+=bytes;
        return result;
    }
    /// Читает массив фиксированных записей.
    View array(size_t stride){return take(count()*stride);}
};
/// Обрабатывает сжатые координаты всех кадров Mesh и LodMesh.
void unrealFrames(Bytes& out,UnrealCursor cursor,bool lod,Report& log);
}
