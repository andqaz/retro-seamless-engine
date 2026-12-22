/**
 * Выбор модели и новой копии для вызова из WinUI.
 * Диалоги работают в процессе конвертера и не блокируют библиотеку игр.
 */
#pragma once
#include <commdlg.h>
#include <filesystem>
#include <stdexcept>
#pragma comment(lib,"comdlg32.lib")
#pragma comment(lib,"user32.lib")

namespace rse::skin {
/// Заполняет пути для конвертера. Возвращает false при отмене, сообщает об ошибке диалога исключением.
inline bool selectModel(std::filesystem::path& source,std::filesystem::path& target) {
    wchar_t path[32768]{};
    OPENFILENAMEW dlg{};
    dlg.lStructSize=sizeof(dlg);
    dlg.lpstrFilter=L"3D models\0*.mdl;*.md2;*.md3;*.3ds;*.dff;*.abc;*.ltb;*.bin;*.u;*.usx;*.fce;*.crp;*.tan;*.skb;*.ogf;*.kfs;*.w3d\0";
    dlg.lpstrTitle=L"RSE Geometry · Choose a model";
    dlg.lpstrFile=path;
    dlg.nMaxFile=_countof(path);
    dlg.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(!GetOpenFileNameW(&dlg)) {
        if(CommDlgExtendedError())throw std::runtime_error("Unable to open the model picker");
        return false;
    }
    source=path;
    auto ext=source.extension().wstring();
    auto name=source.parent_path()/(source.stem().wstring()+L"-smooth"+ext);
    if(name.native().size()>=_countof(path))throw std::runtime_error("Path too long");
    wcscpy_s(path,name.c_str());
    dlg.lpstrDefExt=ext.c_str()+1;
    dlg.lpstrTitle=L"Save a new model · Existing files cannot be replaced";
    dlg.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
    if(!GetSaveFileNameW(&dlg)) {
        if(CommDlgExtendedError())throw std::runtime_error("Unable to open the destination picker");
        return false;
    }
    target=path;
    return true;
}
}
