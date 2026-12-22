/**
 * Анализ завершённых Present из CSV. Один расчёт обслуживает график,
 * медиану, длинные кадры и оценку минимальной частоты в худшем проценте.
 */
#pragma once
#include <filesystem>
#include <vector>

/// Значения времени в миллисекундах, частота в кадрах за секунду.
struct Stats {
    double fps{}, median{}, p95{}, worst{}, low{}, seconds{};
    unsigned stalls{};
    std::vector<double> samples;
};

/// Читает завершённые строки. Нулевой предел выбирает весь запуск.
Stats analyze(const std::filesystem::path &csv, unsigned limit);
