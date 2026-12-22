/**
 * Защищает настройки библиотеки от записи из двух окон RSE.
 * Точка входа удерживает мьютекс до завершения работы WinUI.
 * Идентификатор каталога объединяет разные пути к одной установке.
 */
#pragma once
#include "app_paths.hpp"
#include <winrt/base.h>
#include <string>

namespace rse {
/// Удерживает право запуска в пределах текущего сеанса Windows.
class LibraryInstance {
    std::wstring property;
    winrt::handle guard;
    static BOOL CALLBACK activate(HWND window,LPARAM parameter) {
        if(!GetPropW(window,reinterpret_cast<LPCWSTR>(parameter))) return TRUE;
        if(IsIconic(window)) ShowWindowAsync(window,SW_RESTORE);
        SetForegroundWindow(window);
        return FALSE;
    }
public:
    /// Проверяет каталог до чтения профилей. Ошибки Win32 передаются точке входа.
    bool acquire() {
        auto root=AppPaths::resolve({}).root;
        auto raw=CreateFileW(root.c_str(),FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS,nullptr);
        if(raw==INVALID_HANDLE_VALUE) winrt::throw_last_error();
        winrt::handle dir(raw);
        BY_HANDLE_FILE_INFORMATION info{};
        winrt::check_bool(GetFileInformationByHandle(dir.get(),&info));
        property=L"RSE.Library."+std::to_wstring(info.dwVolumeSerialNumber)+L"."+
            std::to_wstring(info.nFileIndexHigh)+L"."+std::to_wstring(info.nFileIndexLow);
        const auto name=L"Local\\"+property;
        auto handle=CreateMutexW(nullptr,FALSE,name.c_str());
        auto error=GetLastError();
        guard.attach(handle);
        if(!guard) winrt::throw_last_error();
        if(error!=ERROR_ALREADY_EXISTS) return true;
        EnumWindows(activate,reinterpret_cast<LPARAM>(property.c_str()));
        return false;
    }
    /// Связывает видимое окно с библиотекой для повторного запуска.
    void publish(HWND window) const {
        winrt::check_bool(SetPropW(window,property.c_str(),reinterpret_cast<HANDLE>(1)));
    }
};
}
