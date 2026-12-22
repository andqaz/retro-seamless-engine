/**
 * Единый каталог подписей WinUI и языков приложения.
 * Идентификаторы элементов, команды движков и данные пользователя не переводятся.
 */
#pragma once
#include <filesystem>
#include <string>
#include <winrt/base.h>

namespace rse::i18n {
/// Порядок используется только в списке выбора. В профиле хранится код языка.
inline constexpr const wchar_t* codes[]={L"auto",L"en",L"zh",L"es",L"fr",L"pt",L"ru",L"de",L"kk"};
/// Возвращает индекс языка или 0 для системного выбора и неизвестных кодов.
inline int index(std::wstring_view code) {
    for(int i=1;i<int(std::size(codes));++i) if(code==codes[i]) return i;
    return 0;
}
/// Возвращает язык текущего сеанса с учётом системного выбора.
std::wstring languageCode();
/// Загружает словарь один раз при запуске. При ошибке остаётся английский оригинал.
void initialize(const std::filesystem::path& resources,std::wstring_view preference);
/// Возвращает неизменяемую строку до конца сеанса или переданный литерал.
const wchar_t* label(const wchar_t* source);
/// Подставляет экранированные подписи в разрешённые атрибуты шаблона.
winrt::hstring markup(const std::string& xml);
}
