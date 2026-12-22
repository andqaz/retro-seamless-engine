/**
 * Сводка доступных входов рендера для диагностики профиля.
 * Учитывает лишь маркеры, добавленные после старта данного процесса.
 * Не передаёт в отчёт строки журнала или имена пользовательских файлов.
 */
#pragma once
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace rse {
/// Различает реально наблюдавшиеся входы и данные, которые RSE не получает.
struct FrameInputs {
    const wchar_t* route=L"Unconfirmed";
    const wchar_t* mode=L"Unconfirmed";
    bool color{},depth{},contact{},projectedShadow{},projection{},normals{},motion{},mask{},light{},materials{};
};

/// Преобразует код выбранного алгоритма в имя для диагностического отчёта.
inline const wchar_t* reconstructionName(int value) {
    return value==3?L"Pixel grid":value==2?L"Temporal":value==1?L"Spatial":L"Classic";
}

/// Разбирает до 64 КиБ новых событий. Не считает наличие устройства
/// доказательством активной обработки или наличия векторов движения.
inline FrameInputs readFrameInputs(const std::filesystem::path& path,std::uintmax_t start) {
    FrameInputs result;
    std::ifstream file(path,std::ios::binary);
    if(!file || start>std::uintmax_t(INT64_MAX)) return result;
    file.seekg(static_cast<std::streamoff>(start));
    char line[256]{};
    for(int i=0;i<256 && file.getline(line,sizeof(line));++i) {
        std::string_view text(line);
        if(text.ends_with('\r')) text.remove_suffix(1);
        if(!text.ends_with(" hr=00000000")) continue;
        if(text.starts_with("WGL ")) result.route=L"OpenGL";
        if(text.starts_with("D3D8 ")) result.route=L"Direct3D 8";
        if(text.starts_with("RSE HAL ")) result.route=L"Direct3D 7 / 9Ex";
        if(text.starts_with("GeometryDepth ")) result.depth=true;
        if(text.starts_with("SceneShadowGL ")){
            result.projection=true;
            result.depth=true;
        }
        if(text.starts_with("ContactHalf ")) result.contact=true;
        if(text.starts_with("SoftProjection ")) result.projectedShadow=true;
        if(text.starts_with("Enhance8 ") || text.starts_with("EnhanceGL ") || text.starts_with("Enhance9 ")) {
            result.color=true;
            if(std::wstring_view(result.mode)==L"Unconfirmed") result.mode=L"Classic";
        }
        if(text.starts_with("TemporalGL ")) result.mode=L"Temporal";
        if(text.starts_with("GridGL ")) result.mode=L"Pixel grid";
        if(text.starts_with("SpatialGL ")) result.mode=L"Spatial";
    }
    return result;
}
}
