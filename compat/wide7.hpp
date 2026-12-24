/**
 * Согласует логическое поле Direct3D 7 с широким физическим буфером.
 * Движок сохраняет свои координаты выбора 4:3. Мир получает дополнительный
 * обзор по бокам, а экранные вершины сдвигаются без масштабирования.
 */
#pragma once
#include <bit>
#include <span>
#include <vector>
#include <algorithm>

class WideOutput {
    unsigned logical{}, physical{}, rows{}, format{};
    std::vector<unsigned> transfer;
public:
    /// Устанавливает размер отрисовки без изменения координат внутри приложения.
    unsigned configure(unsigned w, unsigned h, unsigned desktop, unsigned screenHeight, bool wide) {
        logical=w;
        rows=h;
        physical=wide && desktop>w && desktop<=screenExtent && h==screenHeight ? desktop : w;
        format=0;
        return physical;
    }
    /// Сохраняет верхний левый угол области в координатах центрального поля.
    unsigned inset() const { return (physical-logical)/2; }
    /// Меняет только копию пакета. Клиентские массивы программы остаются неизменными.
    void adjust(std::span<unsigned> p) {
        if (logical==physical || p.empty()) return;
        if(p[0]==RD_CLEAR && p.size()>=9) {
            // Глубина вне логического экрана также должна очищаться каждый кадр.
            for(size_t i=5;i+3<p.size();i+=4){
                if(!p[i] && p[i+2]==logical)p[i+2]=physical;
                else {p[i]+=inset();p[i+2]+=inset();}
            }
        } else if(p[0]==RD_VIEWPORT && p.size()==7) {
            if(!p[1] && p[3]==logical) p[3]=physical;
            else p[1]+=inset();
        } else if(p[0]==RD_TRANSFORM && p.size()==18 && p[1]==D3DTS_PROJECTION) {
            const float scale=float(logical)/physical;
            for(unsigned index:{2u,6u,10u,14u})
                p[index]=std::bit_cast<unsigned>(std::bit_cast<float>(p[index])*scale);
        } else if(p[0]==RD_FVF && p.size()==2) {
            format=p[1];
        } else if((p[0]==RD_DRAW || p[0]==RD_INDEXED) && p.size()>=4 && (format&14)==4) {
            const auto stride=vertexBytes(format)/4;
            if(!stride) return;
            const size_t first=p[0]==RD_DRAW ? 3 : 4+vertexCount(p[1],p[2]);
            for(size_t i=first;i<p.size();i+=stride)
                p[i]=std::bit_cast<unsigned>(std::bit_cast<float>(p[i])+inset());
        }
    }
    /// Возвращает приложению исходную область и проекцию для обратного
    /// преобразования позиции мыши в луч выбора на игровой карте.
    void restore(std::span<unsigned> p) const {
        if(logical==physical || !logical || p.size()<5 || p[0]!=RD_QUERY) return;
        if (p[1]==RD_VIEWPORT && p.size()==11) {
            if(!p[5] && p[7]==physical) p[7]=logical;
            else if(p[5]>=inset()) p[5]-=inset();
        } else if (p[1]==RD_TRANSFORM && p[2]==D3DTS_PROJECTION && p.size()==21) {
            const float scale=float(physical)/logical;
            for(unsigned index:{5u,9u,13u,17u})
                p[index]=std::bit_cast<unsigned>(std::bit_cast<float>(p[index])*scale);
        }
    }
    /// Передаёт строки с исходным шагом при блокировке обратного буфера.
    HRESULT execute(RseD3d &gpu, VgaPorts::GlFrame &frame, std::span<unsigned> p) {
        const bool read=p.size()>=5 && p[0]==RD_QUERY && p[1]==RD_BACK_ROWS;
        if(logical==physical || !logical || (!read && p[0]!=RD_BACK_ROWS)) {
            const auto status=gpu.execute(p,frame);
            if(SUCCEEDED(status)) restore(p);
            return status;
        }
        const unsigned head=read?5:3;
        if(p.size()<head) return D3DERR_INVALIDCALL;
        unsigned count=p[read?3:2];
        if(count>rows || p.size()!=head+count*logical) return D3DERR_INVALIDCALL;
        transfer.assign(head+count*physical,0);
        std::copy_n(p.begin(),head,transfer.begin());
        if(read) transfer[4]=count*physical*4;
        else for(unsigned y=0;y<count;y++)
            std::copy_n(p.begin()+head+y*logical,logical,transfer.begin()+head+y*physical+inset());
        const auto hr=gpu.execute(transfer,frame);
        if(read && SUCCEEDED(hr)) for(unsigned y=0;y<count;y++)
            std::copy_n(transfer.begin()+head+y*physical+inset(),logical,p.begin()+head+y*logical);
        return hr;
    }
};
