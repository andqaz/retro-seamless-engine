/**
 * Подготовка памяти ответа RGL для гостевых клиентов OpenGL и Direct3D.
 * WHPX переводит все адреса до записи результата. Windows 98 выделяет
 * физические страницы по первому обращению из гостевого кода.
 */
#pragma once

/// Касается каждой страницы выходного диапазона в словах, включая неполную последнюю.
/// Содержимое диапазона до вызова драйвера не сохраняется.
inline void prepareReadback(volatile unsigned *words, unsigned count) {
    constexpr unsigned pageWords = 4096 / sizeof(unsigned);
    for (unsigned i = 0; i < count; i += pageWords)
        words[i] = 0;
    if (count)
        words[count - 1] = 0;
}
