/**
 * Однократная обработка повторяющихся карт материалов старых OpenGL-движков.
 * Адаптер передаёт управление после отрисовки мира в активном контексте.
 */
#pragma once
namespace rse::material {
/// Готовит ограниченную порцию текстур, не изменяя игровые архивы.
void process();
#ifdef RSE_ATLAS_RGB
/// Передаёт RGB-карту в текущий контекст. При отказе остаётся штатный путь Studio.
bool registerRGB(unsigned id,unsigned width,unsigned height,const unsigned char* rgb);
/// Количество полноцветных карт, загруженных с момента смены карты.
unsigned colorCount();
#endif
/// Регистрирует ID и исходный размер атласа до обработки в текущем контексте.
void registerCharacter(unsigned id,unsigned width,unsigned height);
/// Возвращает число атласов, обработанных моделью персонажей за цикл загрузки.
unsigned characterCount();
#ifdef RSE_DETAIL_ATLAS
/// Возвращает число атласов, для которых подтверждён вывод четырёхкратного размера.
unsigned fineCharacterCount();
#endif
/// Число текстур, подготовленных сетью за текущий цикл загрузки.
unsigned neuralCount();
/// Число параметров активной сети окружения либо ноль при резервной фильтрации.
unsigned networkSize();
/// Отмечает загрузку нового уровня или смену видеорежима.
void restart();
/// Удаляет собственные ресурсы, если контекст ещё существует.
void release();
}
