/**
 * Поиск в каталоге Steam и получение иллюстраций по AppID.
 * Сетевые операции выполняются вне UI и не изменяют установку игры.
 */
#pragma once
#include "model_data.hpp"
#include <string>

namespace rse::art {
/// Загружает ограниченный по размеру ответ HTTPS без cookies и перенаправлений.
mesh::Bytes get(const wchar_t* host,const std::wstring& path,size_t limit);
/// Запись магазина без локальных путей и сведений об аккаунте.
enum class Catalog { Steam, Gog, Wikipedia };
struct Match { unsigned id; std::wstring title; Catalog source{Catalog::Steam}; };
/// Одно или два доступных изображения выбранной игры.
struct Pictures { mesh::Bytes cover,banner,icon; std::wstring story; };
/// Возвращает до 12 совпадений. Ошибки сети передаются вызывающему коду.
std::vector<Match> search(const std::wstring& title);
/// Получает краткое описание приложения. Вызывать вне потока интерфейса.
std::wstring description(unsigned id,const std::wstring& code);
/// Загружает запрошенные размеры с CDN Steam. Недоступная картинка остаётся пустой.
Pictures download(unsigned id,bool cover=true,bool banner=true,bool icon=false);
}
