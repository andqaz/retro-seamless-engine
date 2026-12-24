/**
 * Параметры изображения для одной игры. Профиль не меняет разрешение,
 * соотношение сторон, скорость, раскладку или параметры подключения.
 */
#pragma once

namespace rse {
enum class Quality { Original, Balanced, High, Maximum, Custom, Textures, Clean, CleanMax };

/// Снимок пользовательских переключателей и интенсивности эффектов.
struct VisualSettings {
    // Разрешает встроенный адаптер вместо захвата окна при наличии поддержки.
    bool preferStudio=true;
    bool lumen2=false;
    bool textureCNN=false;
    bool cleanTextures=false;
    int filter{};
    int reconstruction{}; // 0 — исходное ядро, 1 — один кадр, 2 — перенос истории, 3 — сетка 2×.
    bool smooth{}, effects{}, smoothModels{}, hdTextures{}, worldTextures{};
    bool enhance{}, split{}, windowFilter{};
    int recovery{}, light{}, surface{}, glow{}, atmosphere{}, geometry{};
    int detail=35, color=20, edges=30;
    bool operator==(const VisualSettings&) const = default;
};
}
