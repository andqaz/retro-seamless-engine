/**
 * Каталог видеорежимов основного монитора. Разделяет физические режимы
 * Windows, размеры игрового окна и ограничение конкретного рендера.
 */
#pragma once
#include "display.hpp"
#include <string>
#include <vector>

struct Game;
namespace rse {
/// Порядок значений сохраняется в профиле независимо от перечисления драйвера.
enum class ScreenMode { Automatic, Windowed, Fullscreen, Borderless };
/// Конкретный размер, группа пропорций и происхождение режима.
struct VideoMode { Extent size; std::wstring format; bool physical; };
/// Снимок текущего разрешения и доступных размеров без дубликатов частоты.
struct DisplayCatalog {
    Extent current{};
    std::vector<VideoMode> modes;
};
/// Возвращает размер основного рабочего стола в физических пикселях.
Extent desktopSize();
/// Составляет список при открытии профиля и при обновлении экрана.
DisplayCatalog displayCatalog(const Game& game);
/// Группа пропорций с учётом округлений и типовых вариантов UltraWide.
std::wstring formatOf(Extent size);
/// Есть ли у адаптера способ передать параметры окну или движку.
bool controlsDisplay(const Game& game);
/// Поддерживает ли профиль явное переключение окна и полного экрана.
bool controlsMode(const Game& game);
/// Доступен ли безрамочный режим без изменения разрешения Windows.
bool supportsBorderless(const Game& game);
/// Проверяет поддержку размера полноэкранного режима перед запуском.
bool availableFullscreen(const Game& game,Extent size);
/// Формирует проверенные ключи размера для Source и GoldSrc.
inline std::wstring valveDisplay(Extent size,ScreenMode mode) {
    std::wstring flags=mode==ScreenMode::Fullscreen?L" -fullscreen":
        mode==ScreenMode::Borderless?L" -windowed -noborder -x 0 -y 0":L" -windowed";
    return flags+L" -w "+std::to_wstring(size.width)+L" -h "+std::to_wstring(size.height)+L" -novid";
}
}
