/**
 * Геометрия вывода RSE. Лаунчер и командная строка используют один расчёт
 * вписанного кадра без растяжения и без переключения режима монитора.
 */
#pragma once
#include <algorithm>
#include <array>

namespace rse {
/// Размер в пикселях либо целочисленные пропорции кадра.
struct Extent { int width, height; };
inline constexpr Extent resolutions[]={{0,0},{800,600},{1024,768},{1280,720},{1280,960},
    {1280,1024},{1600,900},{1600,1200},{1920,1080},{1920,1200},{2560,1440},{3440,1440},{3840,2160}};
inline constexpr Extent ratios[]={{0,0},{4,3},{5,4},{16,9},{16,10},{21,9}};
inline constexpr int filters[]={0,2,4,8,16};

/// Нулевой размер означает родное разрешение. Явные пропорции вписываются
/// в выбранный прямоугольник с точностью до двух пикселей.
inline Extent output(Extent desktop,Extent size,Extent ratio,bool legacy) {
    if(!size.width) size=desktop;
    if(!ratio.width) ratio=size;
    int w=(std::min)(size.width,desktop.width);
    int h=(std::min)(size.height,desktop.height);
    if(legacy) {
        w=(std::min)(w,3840);
        h=(std::min)(h,1536);
    }
    if(w*ratio.height>h*ratio.width) w=h*ratio.width/ratio.height;
    else h=w*ratio.height/ratio.width;
    return {w&~1,h&~1};
}
}
