/**
 * Запись интервалов вывода для FrameClock и анализатора лаунчера.
 * Два буфера разделяют подготовку CSV и незавершённый запрос Windows.
 * Все вызовы выполняет поток вывода. Отдельный поток внутри DLL не нужен.
 */
#pragma once
#include <windows.h>
#include <charconv>
#include <cstring>

namespace rse {
/// Пакетный журнал одного сеанса. При недоступности диска отключает измерение,
/// не задерживая игровой цикл в ожидании завершения предыдущего запроса.
class FrameTrace {
    static constexpr unsigned batch=32;
    static constexpr DWORD capacity=32768;
    static constexpr DWORD maxLine=48;
    HANDLE file=INVALID_HANDLE_VALUE;
    OVERLAPPED request{};
    ULONGLONG offset{};
    DWORD used{},pending{};
    unsigned current{},frames{},queued{};
    char buffers[2][capacity];
    bool failed{};

    void fail() noexcept {
        failed=true;
        OutputDebugStringA("RSE: frame trace stopped before completion.\n");
    }

    bool completed(bool wait) noexcept {
        if(!pending) return true;
        DWORD bytes{};
        if(!GetOverlappedResult(file,&request,&bytes,wait)) {
            if(!wait && GetLastError()==ERROR_IO_INCOMPLETE) return false;
            pending=0;
            fail();
            return false;
        }
        const bool all=bytes==pending;
        pending=0;
        if(!all) fail();
        return all;
    }

    void submit(bool wait) noexcept {
        if(!used || failed || !completed(wait)) return;
        request.Offset=static_cast<DWORD>(offset);
        request.OffsetHigh=static_cast<DWORD>(offset>>32);
        DWORD bytes{};
        if(!WriteFile(file,buffers[current],used,&bytes,&request)) {
            if(GetLastError()!=ERROR_IO_PENDING) return fail();
            pending=used;
        } else if(bytes!=used) return fail();
        offset+=used;
        current^=1;
        used=queued=0;
    }
public:
    /// Открывает CSV только при RSE_TRACE и оставляет доступ читателям.
    FrameTrace() noexcept {
        if(!GetEnvironmentVariableA("RSE_TRACE",nullptr,0)) return;
        file=CreateFileW(L"rse-frames.csv",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                         nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OVERLAPPED,nullptr);
        if(file==INVALID_HANDLE_VALUE) { fail(); return; }
        request.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!request.hEvent) { fail(); return; }
        constexpr char header[]="frame,ms\r\n";
        used=sizeof(header)-1;
        std::memcpy(buffers[current],header,used);
        submit(false);
    }
    FrameTrace(const FrameTrace&)=delete;
    FrameTrace& operator=(const FrameTrace&)=delete;

    /// Только при завершении сеанса дожидается записи последнего неполного пакета.
    ~FrameTrace() {
        if(file==INVALID_HANDLE_VALUE) return;
        submit(true);
        completed(true);
        if(request.hEvent) CloseHandle(request.hEvent);
        CloseHandle(file);
    }

    /// Показывает, стоит ли вычислять время кадра в миллисекундах.
    bool active() const noexcept { return file!=INVALID_HANDLE_VALUE && !failed; }

    /// Предлагает накопленные строки к записи при смене фокуса без ожидания.
    void publish() noexcept { submit(false); }

    /// Добавляет интервал в миллисекундах. Формат всегда использует точку.
    void append(double ms) noexcept {
        if(!active()) return;
        if(used>capacity-maxLine) {
            submit(false);
            if(failed || used>capacity-maxLine) return fail();
        }
        auto first=buffers[current]+used;
        auto end=first+maxLine;
        auto number=std::to_chars(first,end-3,++frames);
        if(number.ec!=std::errc{}) return fail();
        *number.ptr=',';
        auto value=std::to_chars(number.ptr+1,end-2,ms,std::chars_format::fixed,4);
        if(value.ec!=std::errc{}) return fail();
        *value.ptr++='\r';
        *value.ptr++='\n';
        used+=static_cast<DWORD>(value.ptr-first);
        if(++queued>=batch) submit(false);
    }
};
}
