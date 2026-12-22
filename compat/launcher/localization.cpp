/**
 * Локализация WinUI из индекса MRT Core рядом с ресурсами приложения.
 * Переводы читаются до создания XAML и не могут добавлять элементы разметки.
 */
#include "localization.hpp"
#include <winrt/Microsoft.Windows.ApplicationModel.Resources.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <map>
#include <windows.h>
#include <vector>

namespace rse::i18n {
namespace {
using Dictionary=std::map<std::wstring,std::wstring,std::less<>>;
Dictionary strings;
std::wstring activeCode=L"en";

std::wstring resolve(std::wstring_view preference) {
    if(int i=index(preference)) return codes[i];
    // Windows возвращает список BCP 47 в порядке предпочтения пользователя.
    ULONG count=0, size=0;
    if(!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME,&count,nullptr,&size) || !size)return L"en";
    std::vector<wchar_t> languages(size);
    if(!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME,&count,languages.data(),&size))return L"en";
    for(const wchar_t* tag=languages.data();*tag;tag+=wcslen(tag)+1) {
        std::wstring_view language(tag);
        if(int i=index(language.substr(0,language.find(L'-'))))return codes[i];
    }
    return L"en";
}

std::wstring escape(std::wstring_view text) {
    std::wstring out;
    for(wchar_t c:text) {
        switch(c) {
        case L'&':out+=L"&amp;";break;
        case L'<':out+=L"&lt;";break;
        case L'>':out+=L"&gt;";break;
        case L'"':out+=L"&quot;";break;
        default:out+=c;
        }
    }
    return out;
}
}

std::wstring languageCode() { return activeCode; }

void initialize(const std::filesystem::path& resources,std::wstring_view preference) {
    strings.clear();
    activeCode=L"en";
    auto code=resolve(preference);
    if(code==L"en")return;
    try {
        using namespace winrt::Microsoft::Windows::ApplicationModel::Resources;
        ResourceManager manager{(resources/L"RSE.pri").wstring()};
        auto map=manager.MainResourceMap().GetSubtree(L"Resources");
        auto source=manager.CreateResourceContext();
        auto target=manager.CreateResourceContext();
        source.QualifierValues().Insert(L"Language",L"en-US");
        target.QualifierValues().Insert(L"Language",code==L"zh"?L"zh-Hans":code==L"pt"?L"pt-BR":code.c_str());
        Dictionary loaded;
        const auto count=map.ResourceCount();
        for(uint32_t i=0;i<count;++i) {
            auto item=map.GetValueByIndex(i,source);
            auto value=map.GetValue(item.Key(),target).ValueAsString();
            std::wstring text(value);
            if(text.empty() || text.find_first_of(L"{}")!=text.npos ||
               std::any_of(text.begin(),text.end(),[](wchar_t c){return c<32;})) continue;
            loaded.emplace(std::wstring(item.Value().ValueAsString()),std::move(text));
        }
        strings.swap(loaded);
        activeCode=code;
    } catch(const winrt::hresult_error& error) {
        OutputDebugStringW(error.message().c_str());
    }
}

const wchar_t* label(const wchar_t* source) {
    if(!source) return L"";
    auto found=strings.find(std::wstring_view(source));
    return found==strings.end()?source:found->second.c_str();
}

winrt::hstring markup(const std::string& xml) {
    if(strings.empty()) return winrt::to_hstring(xml);
    std::wstring result(winrt::to_hstring(xml));
    constexpr std::wstring_view properties[]={L"Text",L"Content",L"Header",L"PlaceholderText",
        L"ToolTipService.ToolTip",L"AutomationProperties.Name",L"OnContent",L"OffContent",
        L"CloseButtonText",L"Title",L"Subtitle"};
    for(size_t pos=0;(pos=result.find(L"=\"",pos))!=result.npos;) {
        auto start=result.find_last_of(L" \r\n\t",pos)+1;
        auto attribute=std::wstring_view(result).substr(start,pos-start);
        pos+=2;
        auto end=result.find(L'"',pos);
        if(end==result.npos) break;
        if(std::find(std::begin(properties),std::end(properties),attribute)!=std::end(properties)) {
            auto key=result.substr(pos,end-pos);
            for(size_t i=0;(i=key.find(L"&amp;",i))!=key.npos;++i) key.replace(i,5,L"&");
            auto found=strings.find(key);
            if(found!=strings.end()) {
                auto value=escape(found->second);
                result.replace(pos,end-pos,value);
                end=pos+value.size();
            }
        }
        pos=end+1;
    }
    return winrt::hstring(result);
}
}
