/**
 * Общие операции для двоичных мешей старых движков. Проверяет доступ к
 * геометрии и переносит только смещения позиций в выходной буфер конвертера.
 */
#pragma once
#include "catalog.hpp"
#include <cwctype>

namespace rse::skin {
/// Возвращает тройку индексов из потока с 16-битными элементами.
inline Tri tri16(View data,size_t pos) {
    auto f=read<std::array<uint16_t,3>>(data,pos);
    return {f[0],f[1],f[2]};
}
/// Применяет общую коррекцию без перестройки топологии. Возвращает число изменённых вершин.
unsigned adjust(Bytes& out,Surface mesh,const std::vector<size_t>& positions,Report& log);
/// Обрабатывает только подтверждённые по сигнатуре модели. Неизвестный формат отклоняется.
Bytes legacy(View data,const fs::path& ext,Report& log);
/// Проверяет расширение для сканера и диалога выбора файла.
bool legacyExtension(const fs::path& ext);
/// Возвращает распакованный автомобиль RefPack либо отклоняет неверный поток.
Bytes unpackCar(View input);
/// Формирует проверяемое представление RefPack из блоков литералов.
Bytes packCar(View input);
/// Добавляет диапазоны DFF из каталогов IMG v1/v2 после проверки пересечений.
void indexImg(View bytes,const fs::path& file,const fs::path& relative,Catalog& files);
/// Применяет адаптеры Dark Engine к статическим объектам и суставным сеткам.
void darkMesh(Bytes& data,Report& log);
/// Читает геометрию стандартных потоков RenderWare без нативных данных консолей.
void renderWare(Bytes& data,Report& log);
/// Индексирует проверенные секции моделей REZ без извлечения имён.
void indexRez(View bytes,const fs::path& file,const fs::path& relative,Catalog& catalog);
/// Читает жёсткие модели LTB для ПК, отклоняет неподдерживаемые типы поверхностей.
void lithBinary(Bytes& data,Report& log);
/// Разбирает секции Pieces формата LithTech ABC.
void lithTech(Bytes& data,Report& log);
/// Обрабатывает поддерживаемые экспорты пакетов Unreal без изменения смещений объектов.
void unrealPackage(Bytes& data,Report& log);
/// Применяет коррекцию к автомобильным моделям с сохранением вариантов повреждений.
Bytes carModel(View data,Report& log);
}
