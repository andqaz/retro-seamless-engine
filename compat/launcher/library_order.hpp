/**
 * Общие правила представления установленных игр и профилей RSE.
 * Источники представлены независимыми битами. Сортировка не меняет коллекцию игр.
 */
#pragma once
#include "library.hpp"
namespace rse {
enum SourceMask : unsigned { LocalSource=1, SteamSource=2, GogSource=4, AllSources=7 };
/// Возвращает источник запуска независимо от происхождения обложки.
inline unsigned sourceOf(const Game& game) {
    return game.steamId?SteamSource:game.gogId?GogSource:LocalSource;
}
/// Сравнивает заголовки с учётом системной локали и чисел в названии.
inline bool libraryBefore(const std::wstring& a,unsigned aSource,const std::wstring& b,unsigned bSource,unsigned order){
    if(order==4 && aSource!=bSource)return aSource<bSource;
    const auto cmp=CompareStringEx(LOCALE_NAME_USER_DEFAULT,NORM_IGNORECASE|SORT_DIGITSASNUMBERS,
        a.c_str(),-1,b.c_str(),-1,nullptr,nullptr,0);
    return cmp==(order==3?CSTR_GREATER_THAN:CSTR_LESS_THAN);
}
}
