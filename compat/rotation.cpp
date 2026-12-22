/**
 * Две операции Direct3D Retained Mode над кватернионами для старых Win32-клиентов.
 * Хранение скалярной части перед вектором и матрицы с векторами-строками.
 */
#include <windows.h>
#include <cmath>
#pragma comment(linker,"/export:D3DRMMatrixFromQuaternion=_matrix@8")
#pragma comment(linker,"/export:D3DRMQuaternionSlerp=_slerp@16")

/// Записывает поворот без переноса в матрицу Direct3D размером 4×4.
extern "C" void WINAPI matrix(float *m, const float *q) {
    const float w=q[0], x=q[1], y=q[2], z=q[3];
    const float a[16]={1-2*(y*y+z*z),2*(x*y+w*z),2*(x*z-w*y),0,
                       2*(x*y-w*z),1-2*(x*x+z*z),2*(y*z+w*x),0,
                       2*(x*z+w*y),2*(y*z-w*x),1-2*(x*x+y*y),0,
                       0,0,0,1};
    memcpy(m,a,sizeof(a));
}
/// Интерполирует единичные кватернионы по короткой дуге. Допускает совпадение буферов.
extern "C" float *WINAPI slerp(float *out, const float *a, const float *b, float t) {
    float dot=0;
    for (int i=0;i<4;i++) dot+=a[i]*b[i];
    const float sign=dot<0?-1.f:1.f;
    dot*=sign;
    float u=1-t,v=t;
    if (dot<0.99999f) {
        const float theta=std::acos(dot);
        const float divisor=std::sin(theta);
        u=std::sin(u*theta)/divisor;
        v=std::sin(v*theta)/divisor;
    }
    float norm=0;
    for (int i=0;i<4;i++) {
        out[i]=a[i]*u+b[i]*v*sign;
        norm+=out[i]*out[i];
    }
    if (norm>0) for(int i=0;i<4;i++) out[i]/=std::sqrt(norm);
    return out;
}
