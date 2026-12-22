/**
 * Асинхронная оценка доступного времени обработки RGB-кадров D3D11.
 * Проверяет метки предыдущих кадров без ожидания, переключает профиль
 * с гистерезисом и не требует чтения изображения в память процессора.
 */
#pragma once
#include <d3d11.h>
#include <winrt/base.h>

namespace rse::enhance {
/// Измеряет только оконный проход, без Present и времени работы самой игры.
class HistoryBudget {
    winrt::com_ptr<ID3D11Query> interval,begin,end;
    double limit{};
    unsigned frames{},over{},under{};
    bool pending{},recording{},enabled{};
    template<class T>
    static bool ready(ID3D11DeviceContext* context,ID3D11Query* query,T& result) {
        return context->GetData(query,&result,sizeof(T),D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK;
    }
    void collect(ID3D11DeviceContext* context) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT range{};
        UINT64 a{},b{};
        if(!ready(context,interval.get(),range) || !ready(context,begin.get(),a) ||
           !ready(context,end.get(),b)) return;
        pending=false;
        if(range.Disjoint || !range.Frequency || b<=a) return;
        auto ms=1000.*double(b-a)/double(range.Frequency);
        over=ms>limit?over+1:0;
        under=ms<limit*.55?under+1:0;
        if(over>=3) enabled=false;
        if(under>=4) enabled=true;
    }
public:
    /// При недоступности временных меток остаётся однокадровая обработка.
    void setup(ID3D11Device* device,UINT width,UINT height) {
        limit=double(width)*height<=1920.*1080?1.:2.;
        D3D11_QUERY_DESC desc{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
        if(FAILED(device->CreateQuery(&desc,interval.put()))) return;
        desc.Query=D3D11_QUERY_TIMESTAMP;
        if(FAILED(device->CreateQuery(&desc,begin.put()))) return;
        if(FAILED(device->CreateQuery(&desc,end.put()))) return;
        enabled=true;
    }
    /// Выбирает режим следующего прохода, собирая доступные предыдущие результаты.
    bool start(ID3D11DeviceContext* context) {
        if(!end) return false;
        if(pending) collect(context);
        recording=!pending && ++frames%16==0;
        if(recording) {
            context->Begin(interval.get());
            context->End(begin.get());
        }
        return enabled;
    }
    /// Закрывает выборочный замер, не ожидая завершения команд на GPU.
    void finish(ID3D11DeviceContext* context) {
        if(!recording) return;
        context->End(end.get());
        context->End(interval.get());
        pending=true;
        recording=false;
    }
};
}
