/**
 * Общий двоичный формат промежуточной сетки и проверяемые срезы архивов.
 * Используется только при фоновой подготовке моделей на Windows x64.
 */
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <vector>

namespace rse::mesh {
using Bytes=std::vector<unsigned char>;
using View=std::span<const unsigned char>;

/// Прерывает обработку некорректного ресурса до записи архива.
inline void check(bool ok) {
    if(!ok) throw std::invalid_argument("Invalid model data");
}
/// Возвращает только диапазон внутри исходного файла, включая пустые секции.
inline View slice(View data,size_t pos,size_t length) {
    check(pos<=data.size() && length<=data.size()-pos);
    return data.subspan(pos,length);
}
/// Читает невыровненное число в порядке байтов поддерживаемой платформы.
template<class T> T read(View data,size_t pos) {
    T value;
    std::memcpy(&value,slice(data,pos,sizeof(value)).data(),sizeof(value));
    return value;
}
/// Добавляет одно поле сериализуемой записи.
template<class T> void append(Bytes& data,T value) {
    auto pos=data.size();
    data.resize(pos+sizeof(value));
    std::memcpy(data.data()+pos,&value,sizeof(value));
}
/// Копирует проверенную секцию файла.
inline void extend(Bytes& data,View value) {
    data.insert(data.end(),value.begin(),value.end());
}
/// Записывает смещение в уже выделенный заголовок.
inline void field(Bytes& data,size_t pos,size_t value) {
    check(pos+4<=data.size() && value<=INT32_MAX);
    auto number=static_cast<uint32_t>(value);
    std::memcpy(data.data()+pos,&number,4);
}
struct Vec {
    float x,y,z;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(float v) const { return {x*v,y*v,z*v}; }
};
struct Vertex { Vec point, normal; };
struct Corner { unsigned vertex, uv; };
using Face=std::array<Corner,3>;
/// Позиции и нормали всех поз используют единый список треугольников.
struct Model {
    std::vector<std::vector<Vertex>> poses;
    std::vector<std::array<float,2>> uv;
    std::vector<Face> faces;
};
/// Разбивает только общие гладкие рёбра без швов и переворотов граней.
bool refine(Model& model,size_t budget);
/// Делит согласованные рёбра MD3 сразу во всех позах. При отказе модель остаётся прежней.
bool tessellate(Model& model,bool portrait);
/// Проверяет направление граней после квантования координат модели.
bool validPose(const Model& model,size_t pose,std::span<const Vec> decoded);
/// Возвращает преобразованный MD3 либо пустой массив для неизменённой сетки.
Bytes convertMD3(View data,bool portrait=false);
/// Пересобирает MD2 с таблицей нормалей из установленного рендера.
Bytes convertMD2(View data,std::span<const Vec> table);
/// Распаковывает ограниченный исходным размером поток DEFLATE из PK3.
Bytes inflate(View data,size_t size);
/// Создаёт отдельный пакет без изменения исходных файлов. Существующий сохраняется.
unsigned buildPack(const std::filesystem::path& folder,bool md3,const std::atomic<bool>& cancel);
/// Записывает отдельный пакет света для проверенных BSP из PAK или PK3.
void buildLighting(const std::filesystem::path& folder,int version,const std::filesystem::path& target);
}
