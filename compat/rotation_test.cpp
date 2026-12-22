/**
 * Тест ABI D3DRM в x86-процессе. Загружает собранную DLL из каталога стенда
 * и проверяет направление поворота и интерполяцию противоположных знаков.
 */
#include <windows.h>
#include <cmath>
#include <cstring>

namespace {
template<class Fn> Fn symbol(HMODULE dll, const char* name) {
    auto address=GetProcAddress(dll,name);
    Fn result{};
    static_assert(sizeof(result)==sizeof(address));
    std::memcpy(&result,&address,sizeof(result));
    return result;
}
}

int main() {
    auto dll=LoadLibraryExW(L"d3drm.dll",nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
    if(!dll) return 1;
    using Rotate=void (WINAPI*)(float*, const float*);
    using Blend=float* (WINAPI*)(float*, const float*,const float*,float);
    auto rotate=symbol<Rotate>(dll,"D3DRMMatrixFromQuaternion");
    auto blend=symbol<Blend>(dll,"D3DRMQuaternionSlerp");
    if(!rotate || !blend) return 2;
    const float a[]={1,0,0,0}, b[]={0,0,0,1}, c[]={-1,0,0,0};
    float q[4]{}, matrix[16]{};
    if(blend(q,a,b,.5f)!=q) return 3;
    rotate(matrix,q);
    if(std::abs(matrix[0])>1e-5f || std::abs(matrix[1]-1)>1e-5f || matrix[15]!=1) return 4;
    blend(q,a,c,.5f);
    FreeLibrary(dll);
    return q[0]==1?0:5;
}
