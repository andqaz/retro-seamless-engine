/**
 * Сохраняет точность таймеров активной игры под окном фильтра RSE.
 * В Windows 11 полностью перекрытый клиент может получить шаг 15,6 мс.
 * Меняется только политика процесса на время видимого захвата.
 */
#pragma once
#include <windows.h>
#include <winrt/base.h>

namespace rse {
/// Временно разрешает собственные запросы таймера игры без изменения её часов.
class CaptureTimer {
    static constexpr DWORD bit=PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
    winrt::handle process;
    PROCESS_POWER_THROTTLING_STATE saved{PROCESS_POWER_THROTTLING_CURRENT_VERSION,0,0};
    bool applied{},attempted{};

    bool read(PROCESS_POWER_THROTTLING_STATE& state) const {
        return GetProcessInformation(process.get(),ProcessPowerThrottling,&state,sizeof(state))!=FALSE;
    }
public:
    /// При отсутствии прав или поддержки ОС захват продолжает работать как прежде.
    explicit CaptureTimer(unsigned pid)
        :process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_SET_INFORMATION,FALSE,pid)) {}

    /// Включает точный режим в фокусе и возвращает прежний при переключении окон.
    void active(bool enabled) {
        if(!process || enabled==attempted)return;
        attempted=enabled;
        if(enabled){
            if(!read(saved) || (saved.ControlMask&bit))return;
            auto current=saved;
            current.ControlMask|=bit;
            current.StateMask&=~bit;
            applied=SetProcessInformation(process.get(),ProcessPowerThrottling,&current,sizeof(current))!=FALSE;
        }else if(applied){
            applied=false;
            auto current=saved;
            if(!read(current) || !(current.ControlMask&bit) || (current.StateMask&bit))return;
            current.ControlMask&=~bit;
            current.StateMask=(current.StateMask&~bit)|(saved.StateMask&bit);
            if(!SetProcessInformation(process.get(),ProcessPowerThrottling,&current,sizeof(current)))
                OutputDebugStringW(L"RSE: cannot restore capture timer policy\n");
        }
    }
    ~CaptureTimer(){active(false);}
};
}
