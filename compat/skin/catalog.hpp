/**
 * Каталог моделей на диске и внутри архивов. Хранит ссылки на диапазоны,
 * чтобы при пакетной подготовке держать в памяти одну модель за раз.
 */
#pragma once
#include "skin.hpp"
#include <functional>
#include <iosfwd>
namespace rse::skin {
namespace fs=std::filesystem;
/// Относительное имя назначается сканером после проверки границ и структуры контейнера.
struct Asset {
    fs::path source;
    uint64_t offset{},size{};
    bool ambiguous{},zip{};
    unsigned expanded{},crc{};
};
using Catalog=std::map<fs::path,Asset>;
/// Перестраивает проверенную тройку Source с общими индексами. Работает на временных копиях.
unsigned densifySource(Bytes& mdl,Bytes& vtx,Bytes& vvd);
/// Сглаживает совместимую сетку Source на месте. Возвращает число перемещённых вершин.
unsigned smoothSource(View mdl,View vtx,Bytes& vvd,int level);
/// Создаёт мод из выбранного каталога Source без перезаписи исходной игры.
int prepareSource(const fs::path& source,const fs::path& target,int level,bool lighting=false);
/// Возвращает относительный путь к готовым LMP либо пустой путь для неподдерживаемых карт.
fs::path sourceLighting(const fs::path& base,const fs::path& target);
/// Возвращает копию блока сущностей с настройкой теней либо пустой массив.
/// Читает проверенные диапазоны BSP, при ошибке ввода прерывает подготовку.
Bytes shadowEntities(std::ifstream& input,View header,uint64_t fileSize);
/// Проверяет ориентацию граней после квантования при неизменной топологии.
bool stablePose(const Surface& src,const Surface& dst);
/// Переносит допустимые смещения TAN и SKB в копию модели и заполняет отчёт.
Bytes ritual(View data,Report& report);
/// Сглаживает позы IDPO и IDP2, сохраняя индексы, размеры и исходные UV.
Bytes aliasModel(View data,Report& report);
/// Пересобирает анимированные поверхности MD3 и добавляет первую позу в отчёт.
Bytes animatedMD3(View data,Report& report);
/// Обновляет треугольные объекты 3DS в копии без смещения чанков.
Bytes studio3ds(View data,Report& report);
/// Добавляет ссылки на совместимые модели из ZIP, PACK и BIG.
bool indexContainer(View bytes,const fs::path& file,const fs::path& folder,Catalog& catalog);
/// Собирает диапазоны W3D и несжатых OGF. Не извлекает исполняемые файлы.
void indexArchive(const fs::path& file,const fs::path& relative,Catalog& files,unsigned& unresolved);
/// Публикует результат в новом каталоге. Для повторного запуска проверяет отпечаток источника.
int prepare(const fs::path& source,const fs::path& output,int quality,bool install,bool useHD=false);
/// Переносит сетку XBF через smooth и возвращает проверенное дерево объектов.
Bytes xbf(View data,Report& report);
/// Удваивает RGBA8 в контейнере RST1. Отклоняет неверные размеры и усечённые данные.
Bytes texture2x(View src);
/// Фильтрует совместимую текстуру и возвращает признак изменения пикселей.
bool enhanceMaterial(Bytes& data);
/// Записывает новую пару архивов и сводку, прерываясь на ошибках структуры или записи.
bool rebuildPair(const fs::path& header,const fs::path& input,const fs::path& dest,std::ostream& log);
/// Ограничение дробления задаётся на весь проход отдельного процесса.
extern thread_local int qualityLevel;
}
