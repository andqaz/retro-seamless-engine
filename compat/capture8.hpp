/**
 * Одноразовое чтение цветового буфера Direct3D 8 в диагностическом режиме.
 * Не захватывает рабочий стол, другие окна и содержимое остальных мониторов.
 */
#pragma once
namespace capture8 {
/// Сохраняет RGB кадра в верхнем порядке строк. Ошибка диагностики не прерывает игру.
static bool requested() {
    static unsigned ordinal{};
    static const bool enabled = GetEnvironmentVariableA("RSE_CAPTURE", nullptr, 0) != 0;
    return enabled && (++ordinal==480 || (ordinal%12==0 && DeleteFileW(L"rse-snap.request")));
}
/// Записывает только выбранный этап диагностики.
static void frame(IDirect3DDevice8 *d,const char* path) {
    IDirect3DSurface8 *src{}, *image{};
    D3DSURFACE_DESC desc{};
    D3DLOCKED_RECT data{};
    auto hr=d->lpVtbl->GetBackBuffer(d,0,D3DBACKBUFFER_TYPE_MONO,&src);
    if (SUCCEEDED(hr)) hr=src->lpVtbl->GetDesc(src,&desc);
    if (SUCCEEDED(hr) && desc.Format!=D3DFMT_X8R8G8B8 && desc.Format!=D3DFMT_A8R8G8B8)
        hr=D3DERR_NOTAVAILABLE;
    if (SUCCEEDED(hr)) hr=d->lpVtbl->CreateImageSurface(d,desc.Width,desc.Height,desc.Format,&image);
    if (SUCCEEDED(hr)) hr=d->lpVtbl->CopyRects(d,src,nullptr,0,image,nullptr);
    if (SUCCEEDED(hr)) hr=image->lpVtbl->LockRect(image,&data,nullptr,D3DLOCK_READONLY);
    if (SUCCEEDED(hr)) {
        BITMAPINFOHEADER info{};
        info.biSize=sizeof(info);
        info.biPlanes=1;
        info.biWidth=desc.Width;
        info.biHeight=-LONG(desc.Height);
        info.biBitCount=32;
        info.biSizeImage=desc.Width*desc.Height*4;
        BITMAPFILEHEADER header{};
        header.bfType=0x4d42;
        header.bfOffBits=sizeof(header)+sizeof(info);
        header.bfSize=header.bfOffBits+info.biSizeImage;
        FILE *file{};
        if (!fopen_s(&file,path,"wb")) {
            if (!fwrite(&header,sizeof(header),1,file) || !fwrite(&info,sizeof(info),1,file)) hr=E_FAIL;
            for (UINT y=0;y<desc.Height && SUCCEEDED(hr);++y)
                if (!fwrite(static_cast<BYTE *>(data.pBits)+y*data.Pitch,desc.Width*4,1,file)) hr=E_FAIL;
            if (fclose(file)) hr=E_FAIL;
        } else hr=E_FAIL;
        image->lpVtbl->UnlockRect(image);
    }
    if (image) image->lpVtbl->Release(image);
    if (src) src->lpVtbl->Release(src);
    rse::mode("Readback",desc.Width,desc.Height,hr);
}
}
