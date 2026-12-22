/**
 * Модель пользовательских схем ввода RSE. Общие названия клавиш и индексы
 * кнопок служат источником данных для таблицы, движков и адаптера SDL.
 */
#pragma once
#include <array>
#include <string>
#include <vector>

namespace rse {
/// Порядок соответствует сохранённым схемам и не зависит от языка интерфейса.
enum Button { None, Up, Down, Left, Right, South, East, West, North, LB, RB, LT, RT,
              LS, RS, HatUp, HatDown, HatLeft, HatRight, Back, Start, Count };
/// Одна строка действий. Команды движков задаются только встроенным каталогом.
struct Binding {
    std::wstring label;
    std::string command;
    std::wstring key;
    std::array<int,2> pad{};
    bool fixed=false;
};
/// Схема ввода конкретной игры, включая чувствительность в процентах.
struct Layout {
    std::wstring name=L"Default";
    bool modern=true, controller=false;
    int sensitivity=100, look=100, deadzone=18;
    std::vector<Binding> rows;
};
/// Создаёт рабочую раскладку с учётом возможностей игры.
Layout defaults(const std::wstring& id);
/// Допустимые клавиши для выбора в ячейке. Ввод произвольных команд исключён.
std::vector<std::wstring> keys(const Binding& row);
/// Название кнопки Xbox или PlayStation по номеру в профиле.
const wchar_t* padName(int button,bool sony);
/// Меняет назначение с обменом занятых кнопок. При несовместимом обмене возвращает false.
bool assign(Layout& profile,size_t row,int column,int value);
/// Добавляет новую схему или копию текущей с уникальным именем.
bool addLayout(std::vector<Layout>& layouts,Layout layout,std::wstring name);
}
