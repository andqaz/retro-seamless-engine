/**
 * Диагностический снимок и выборка параметров проекции внутри RSE HAL.
 * Захватывает только обратный буфер текущей игры по флагу RSE_CAPTURE.
 */
#pragma once
namespace probe7 {
inline bool enabled() {
    static const bool value=GetEnvironmentVariableA("RSE_CAPTURE",nullptr,0)!=0;
    return value;
}
/// Выбирает один Present для записи обеих стадий без сдвига камеры.
inline bool requested() {
    if (!enabled()) return false;
    static unsigned frame{};
    return ++frame==120 || (frame%12==0 && GetFileAttributesW(L"rse-snap.request")!=INVALID_FILE_ATTRIBUTES &&
        DeleteFileW(L"rse-snap.request"));
}
/// Сохраняет выбранную стадию без переворота строк D3D9.
inline void capture(RseD3d &d, unsigned w, unsigned h,const char* name) {
    Microsoft::WRL::ComPtr<IDirect3DSurface9> src;
    D3DLOCKED_RECT lock{};
    if (FAILED(d.readWindow(&src)) || FAILED(src->LockRect(&lock,nullptr,D3DLOCK_READONLY))) return;
    FILE *f{};
    if (!fopen_s(&f,name,"wb")) {
        BITMAPINFOHEADER info{};
        info.biSize=sizeof(info);
        info.biWidth=w;
        info.biHeight=-LONG(h);
        info.biPlanes=1;
        info.biBitCount=32;
        BITMAPFILEHEADER header{};
        header.bfType=0x4d42;
        header.bfOffBits=sizeof(header)+sizeof(info);
        header.bfSize=header.bfOffBits+4*w*h;
        fwrite(&header,sizeof(header),1,f);
        fwrite(&info,sizeof(info),1,f);
        for(unsigned i=0;i<h;i++) fwrite(static_cast<BYTE*>(lock.pBits)+i*lock.Pitch,4,w,f);
        fclose(f);
    }
    src->UnlockRect();
}
inline void projection(std::span<unsigned> p) {
    if (!enabled()) return;
    static unsigned count{};
    if (count>=90) return;
    static unsigned fvf{};
    if (p[0]==RD_FVF) fvf=p[1];
    if(p[0]!=RD_VIEWPORT && p[0]!=RD_DRAW && p[0]!=RD_INDEXED &&
        !(p[0]==RD_TRANSFORM && p[1]==D3DTS_PROJECTION)) return;
    FILE *f{};
    if(!fopen_s(&f,"projection.log","a")) {
        ++count;
        if(p[0]==RD_VIEWPORT) fprintf(f,"VP %u %u %u %u\n",p[1],p[2],p[3],p[4]);
        else if(p[0]==RD_TRANSFORM) {
            D3DMATRIX m;
            memcpy(&m,p.data()+2,sizeof(m));
            fprintf(f,"Projection %.4f %.4f %.4f %.4f\n",m._11,m._22,m._33,m._34);
        } else {
            const auto offset=p[0]==RD_DRAW ? 3 : 4+3*p[2];
            if(offset+1<p.size()) fprintf(f,"fvf=%x %u %.2f %.2f\n",fvf,p[2],
                std::bit_cast<float>(p[offset]),std::bit_cast<float>(p[offset+1]));
        }
        fclose(f);
    }
}
}
