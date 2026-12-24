/**
 * Фоновое увеличение статических материалов DirectDraw. Рабочий поток
 * получает только копию пикселей. Проверка актуальности и замена ресурса
 * выполняются на потоке рендера при повторной привязке поверхности.
 */
#pragma once
#include "map7.hpp"
#include <atomic>
#include <memory>

namespace rse7::scaling {
constexpr unsigned capacity=12;
constexpr unsigned budget=128u<<20;
struct Task {
    Surface* owner{};
    unsigned handle{},w{},h{},pitch{},format{};
    std::vector<BYTE> source,result;
    bool valid{};
    std::atomic_bool done{};
};
struct Slot {
    ULONGLONG eligible{};
    Task* pending{};
    bool skip{};
};
// Очередь живёт до выхода процесса. В DllMain нельзя ждать окончания работы.
struct Queue {
    Slot slots[textureSlots]{};
    Task jobs[capacity]{};
    ULONGLONG lastUpload{};
    std::atomic_uint workers{};
};
inline Queue& queue(){
    static auto* state=new Queue;
    return *state;
}

/// Вычисляет один материал без доступа к устройству и памяти игры.
inline DWORD WINAPI process(void* context) noexcept {
    auto& job=*static_cast<Task*>(context);
    job.valid=rse::maps::prepare7(job.result,job.source.data(),job.w,job.h,job.pitch,job.format,true,false);
    --queue().workers;
    job.done.store(true,std::memory_order_release);
    return 0;
}

/// Сбрасывает устаревший запрос. Изменяемые текстуры остаются в исходном размере.
inline void reset(Surface& s){
    auto& slot=queue().slots[s.handle];
    slot={GetTickCount64()+180,nullptr,s.resident};
}

/// Возвращает готовую копию только для неизменившейся поверхности с тем же содержимым.
inline Task* poll(Surface& s,unsigned format){
    auto& state=queue();
    auto& slot=state.slots[s.handle];
    auto now=GetTickCount64();
    if(slot.skip || now<slot.eligible || state.lastUpload+15>now)return nullptr;
    if(auto* task=slot.pending){
        if(!task->done.load(std::memory_order_acquire))return nullptr;
        slot.pending=nullptr;
        slot.skip=true;
        if(s.data && task->valid && task->owner==&s && task->format==format && task->pitch==s.pitch &&
           task->w==s.width && task->h==s.height &&
           !std::memcmp(task->source.data(),s.data,task->source.size())){
            state.lastUpload=now;
            return task;
        }
        return nullptr;
    }
    if(!s.data || s.width<32 || s.height<32 || s.width>256 || s.height>256 ||
       (s.width&(s.width-1)) || (s.height&(s.height-1)) || format>23 ||
       s.pitch>4096 || s.pitch<s.width*(format==23?2u:4u)){
        slot.skip=true;
        return nullptr;
    }
    if(state.workers.load()>=2)return nullptr;
    Task* job=nullptr;
    for(auto& item:state.jobs){
        if(!item.owner){job=&item;break;}
        if(!item.done.load(std::memory_order_acquire))continue;
        auto& previous=state.slots[item.handle];
        if(previous.pending==&item){
            if(surfaces[item.handle]==item.owner && now<previous.eligible+3000)continue;
            previous.pending=nullptr;
        }
        job=&item;
        break;
    }
    slot.eligible=now+100;
    if(!job)return nullptr;
    if(format==21){
        for(unsigned y=0;y<s.height;++y)for(unsigned x=0;x<s.width;++x)
            if(s.data[y*s.pitch+x*4+3]!=255){slot.skip=true;return nullptr;}
    }
    unsigned used=0;
    for(auto* other:surfaces)
        if(other && other->resident && other->scaledTexture)used+=other->pitch*other->height*16;
    if(used+s.pitch*s.height*16>budget){slot.eligible=now+1000;return nullptr;}
    try {job->source.assign(s.data,s.data+s.pitch*s.height);}
    catch(const std::bad_alloc&){slot.skip=true;return nullptr;}
    job->owner=&s;
    job->handle=s.handle;
    job->w=s.width;job->h=s.height;job->pitch=s.pitch;job->format=format;
    job->done=false;
    ++state.workers;
    if(!QueueUserWorkItem(process,job,WT_EXECUTEDEFAULT)){
        --state.workers;
        job->owner=nullptr;
        return nullptr;
    }
    slot.pending=job;
    return nullptr;
}
}
