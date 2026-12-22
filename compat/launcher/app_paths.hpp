/**
 * Разделяет файлы программы и переносимые данные библиотеки.
 * Пути привязаны к EXE, чтобы ярлык и чужой рабочий каталог не меняли ресурсы.
 */
#pragma once
#include <windows.h>
#include <filesystem>
#include <system_error>

namespace rse {
/// Возвращает абсолютный каталог запущенного EXE либо ошибку Windows.
inline std::filesystem::path executableDirectory() {
    wchar_t path[32768]{};
    const auto length=GetModuleFileNameW(nullptr,path,32768);
    if(!length || length==32768)
        throw std::system_error(int(GetLastError()),std::system_category(),"RSE executable path");
    return std::filesystem::path(path).parent_path();
}

/// Описывает размещение файлов для переносимой и исходной сборок.
struct AppPaths {
    std::filesystem::path root, resources, modules;

    /// Указанный каталог данных изолирует тестовые профили от пользовательских.
    static AppPaths resolve(const std::filesystem::path& data) {
        const auto bin=executableDirectory();
#ifdef RSE_PORTABLE
        // Только локальная сборка проекта использует общую библиотеку. В ZIP маркера нет.
        const auto project=bin.parent_path().parent_path();
        const bool local=bin.filename()==L"windows" && bin.parent_path().filename()==L"output"
            && std::filesystem::exists(bin/L".rse-workspace") && std::filesystem::exists(project/L"build.cmd")
            && !std::filesystem::exists(bin/L"user-data");
        return {data.empty()?(local?project:bin):data,bin/L"resources",bin/L"modules/x86"};
#else
        const auto root=data.empty()?bin.parent_path().parent_path():data;
        return {root,root/L"build/launcher",root/L"build/compat"};
#endif
    }
};
}
