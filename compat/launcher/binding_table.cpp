/**
 * Редактируемая таблица WinUI. Одна строка соответствует действию,
 * выбор в ячейке обновляет зависимые ячейки без сброса положения прокрутки.
 */
#define NOMINMAX
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include "dashboard.hpp"
#include "localization.hpp"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Controls;

namespace {
constexpr const wchar_t* columns[]={L"Key",L"Xbox",L"Sony"};
void sync(const StackPanel& body,const rse::Layout& layout) {
    for(unsigned i=0;i<layout.rows.size();++i) {
        auto row=body.Children().GetAt(i).as<Grid>();
        auto& binding=layout.rows[i];
        auto keys=rse::keys(binding);
        auto key=std::find(keys.begin(),keys.end(),binding.key);
        row.FindName(L"Key").as<ComboBox>().SelectedIndex(int(key-keys.begin()));
        for(int c=1;c<3;++c)
            row.FindName(columns[c]).as<ComboBox>().SelectedIndex(binding.pad[c-1]);
    }
}
}

void Dashboard::buildTable() {
    auto panel=root.FindName(L"BindingRows").as<StackPanel>();
    auto& layout=library.games[selected].layout();
    std::ifstream file(library.paths.resources/L"BindingRow.xaml");
    if(!file) throw hresult_error(E_FAIL,rse::i18n::label(L"Missing BindingRow.xaml"));
    std::ostringstream xml;
    xml<<file.rdbuf();
    auto source=rse::i18n::markup(xml.str());
    panel.Children().Clear();
    for(size_t i=0;i<layout.rows.size();++i) {
        auto row=Markup::XamlReader::Load(source).as<Grid>();
        const auto& binding=layout.rows[i];
        row.FindName(L"Action").as<TextBlock>().Text(rse::i18n::label(binding.label.c_str()));
        for(int col=0;col<3;++col) {
            auto cell=row.FindName(columns[col]).as<ComboBox>();
            Automation::AutomationProperties::SetName(cell,std::wstring(rse::i18n::label(binding.label.c_str()))+L" · "+(col==2?L"DualShock":columns[col]));
            if(!col) {
                for(auto& key:rse::keys(binding)) cell.Items().Append(box_value(hstring(key)));
                cell.IsEnabled(!binding.fixed);
            } else {
                for(int n=0;n<rse::Count;++n)
                    cell.Items().Append(box_value(hstring(rse::padName(n,col==2))));
            }
            cell.SelectionChanged([this,i,col](auto&& sender,auto&&){
                if(updatingControls || loading) return;
                int value=sender.template as<ComboBox>().SelectedIndex();
                if(value<0) return;
                auto& active=library.games[selected].layout();
                bool accepted=rse::assign(active,i,col,value);
                updatingControls=true;
                sync(root.FindName(L"BindingRows").as<StackPanel>(),active);
                updatingControls=false;
                controlMessage(accepted?L"":rse::i18n::label(L"Choose another key. Wheel directions are reserved for weapon switching."));
                if(accepted) save();
            });
        }
        panel.Children().Append(row);
    }
    sync(panel,layout);
}
