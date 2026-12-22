/**
 * Вертикальные сечения анимированной модели для мягкой тени от стены.
 * Накапливаются по фактическим вершинам всех частей Studio, без таблиц
 * имён моделей и костей. В шейдер передаются только четыре сечения.
 */
#pragma once
#include "floor_shadow.hpp"

namespace rse::studio {
/// Хранит первые и вторые моменты в локальных координатах для устойчивости.
class PoseProfile {
    using Point=bsp::Point;
    struct Bin {
        Point total{};
        float square{};
        unsigned count{};
        void add(Point p){
            total=total+p;
            square+=p.x*p.x+p.y*p.y;
            ++count;
        }
    };
    std::array<Bin,32> bins{};
    static constexpr float step=5.25f;
    float height{};
public:
    /// Добавляет часть сетки до проекции на пол. Начало координат едино для всех частей.
    void append(const std::vector<Point>& vertices,Point base){
        for(Point p:vertices){
            p=p-base;
            if(p.z<0 || p.z>=step*bins.size())continue;
            bins[size_t(p.z/step)].add(p);
            height=std::max(height,p.z);
        }
    }
    /// Объединяет части единой модели, включая голову и аксессуары.
    void merge(const PoseProfile& part){
        for(size_t i=0;i<bins.size();++i){
            bins[i].total=bins[i].total+part.bins[i].total;
            bins[i].square+=part.bins[i].square;
            bins[i].count+=part.bins[i].count;
        }
        height=std::max(height,part.height);
    }
    /// Выдаёт центры и среднеквадратичный радиус сечений от основания к вершине.
    /// В пустом сечении используется ось модели. Возвращается высота над полом.
    template<class Sections> float resolve(Sections& sections)const{
        std::array<Bin,4> combined{};
        for(const auto& bin:bins){
            if(!bin.count)continue;
            float z=bin.total.z/bin.count;
            auto& slice=combined[std::min(size_t(3),size_t(4*z/std::max(1.f,height)))];
            slice.total=slice.total+bin.total;
            slice.square+=bin.square;
            slice.count+=bin.count;
        }
        for(size_t i=0;i<combined.size();++i){
            const auto& s=combined[i];
            float inv=1.f/std::max(1u,s.count);
            Point center=s.total*inv;
            float variance=s.square*inv-center.x*center.x-center.y*center.y;
            float radius=std::clamp(std::sqrt(std::max(variance,0.f)),2.f,21.f);
            sections[i]={center.x,center.y,s.count?center.z:height*(float(i)+.5f)*.25f,radius};
        }
        return height;
    }
};
}
