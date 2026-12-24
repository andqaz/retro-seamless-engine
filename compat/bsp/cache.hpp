/**
 * Подготовка и подключение кэша света в локальных копиях Quake.
 * Не изменяет id1, baseq2, baseq3 или наборы для сетевых игр.
 */
#pragma once
#include "../launcher/model_data.hpp"
#include <string>
#include <windows.h>
#include <winrt/base.h>

namespace rse::bsp {
namespace fs=std::filesystem;

/// Описывает источник данных и каталог профиля с отдельными настройками и сохранениями.
struct Cache {
    fs::path root;
    int version;
    fs::path name()const{return version==29?L"pak0.pak":version==38?L"rse-light.pkz":L"rse-light.pk3";}
    fs::path file()const{return root/L"rselumen"/name();}
    /// Проверяет актуальность пакета до переключения игрового каталога.
    bool ready()const{
        if(!version)return false;
        std::error_code ec;
        auto stamp=fs::last_write_time(file(),ec);
        if(ec || !fs::is_regular_file(file(),ec) || !fs::file_size(file(),ec) || ec)return false;
        auto base=root/(version==29?L"id1":version==38?L"baseq2":L"baseq3");
        for(int i=0;i<10;++i){
            auto path=base/(L"pak"+std::to_wstring(i)+(version==46?L".pk3":L".pak"));
            if(!fs::exists(path,ec)){if(ec || !i)return false;continue;}
            if(fs::last_write_time(path,ec)>stamp || ec)return false;
        }
        return true;
    }
    /// Вызывается в рабочем потоке. При недоступности кэша остаётся обычный Lumen.
    void prepare()const noexcept{
        try {
            if(!version || ready() || fs::exists(file()))return;
            mesh::buildLighting(root,version,file());
        } catch(const std::exception& e){
            OutputDebugStringA(e.what());
        } catch(const winrt::hresult_error& e){
            OutputDebugStringW(e.message().c_str());
        }
    }
    /// Подключает выбранные пакеты без копирования. При конфликте оставляет прежний профиль.
    std::wstring mount(const std::wstring& mod)const{
        if(!ready())return {};
        std::wstring target=L"rselumen"+mod;
        if(mod.empty())return target;
        try {
            auto folder=root/target;
            fs::create_directories(folder);
            if(GetFileAttributesW(folder.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return {};
            auto link=[&](const fs::path& src){
                auto dest=folder/src.filename();
                if(!fs::exists(dest))fs::create_hard_link(src,dest);
                return fs::equivalent(src,dest);
            };
            if(!link(file()))return {};
            auto extension=version==46?L".pk3":L".pkz";
            for(auto& entry:fs::directory_iterator(root/mod)){
                auto p=entry.path();
                if(p.extension()==extension && entry.is_regular_file() && !link(p))return {};
            }
            for(auto& entry:fs::directory_iterator(folder)){
                auto p=entry.path();
                if(p.extension()==extension && p.filename()!=name() && !fs::equivalent(p,root/mod/p.filename()))return {};
            }
            return target;
        } catch(const fs::filesystem_error& e){
            OutputDebugStringA(e.what());
            return {};
        }
    }
};
/// Ограничивает подмену карт локальной одиночной игрой с включённым Lumen 2.
template<class Profile> Cache cache(const fs::path& root,const Profile& g){
    bool enabled=g.enhance && g.windowFilter && g.lumen2 && g.light>0 && g.geometry>0 &&
        !g.split && !g.network.join && !g.steamId && !g.external();
    return {root,!enabled?0:g.id==L"quake"?29:g.id==L"quake2"?38:g.id==L"quake3"?46:0};
}
}