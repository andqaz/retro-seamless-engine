/** Общие элементы выбора источников и порядка игр для библиотеки и импорта WinUI. */
#pragma once
#include <functional>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
namespace rse {
/// Локализованное название одного источника или их сочетания.
std::wstring sourceTitle(unsigned mask);
/// Подпись сохранённого режима сортировки.
const wchar_t* orderTitle(unsigned order);
/// Заполняет панель. Отказ обработчика возвращает предыдущий выбор.
void bindSources(winrt::Microsoft::UI::Xaml::Controls::StackPanel const& panel,
                 unsigned initial,std::function<bool(unsigned)> changed);
}
