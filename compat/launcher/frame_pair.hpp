/**
 * Снимки RSE Enhance. Передаёт два буфера одного кадра от D3D11
 * фоновому кодировщику PNG. При обычной игре чтение GPU не выполняется.
 */
#pragma once
#include <d3d11.h>
#include <filesystem>
#include <future>
#include <string>

namespace rse {
/// Проверяет три строки исходного изображения до первого показа оверлея.
/// Полностью чёрная поверхность не должна закрывать живое окно игры.
bool hasFrameContent(ID3D11Device* device,ID3D11Texture2D* texture,const D3D11_BOX& area);

/// Один сеанс записи. Одновременно кодируется не более одной пары.
class FramePair {
    std::future<void> pending;
public:
    /// Копирует оба буфера до Present. Ошибки записи возвращаются через finish.
    void save(ID3D11DeviceContext* context,ID3D11Texture2D* original,ID3D11Texture2D* enhanced,
              std::filesystem::path directory,std::string caption);
    /// Проверяет завершение записи, при wait дожидается результата. Передаёт ошибки кодировщика.
    bool finish(bool wait=false);
};
}
