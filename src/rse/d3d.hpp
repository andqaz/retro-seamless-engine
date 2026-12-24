// Устройство D3D9 хоста для одной гостевой очереди RSE.
// Владеет ресурсами RTX и публикует кадры в общей развёртке VgaPorts.
#pragma once
#include "../vga_ports.hpp"
#include <d3d9.h>
#include "../../guest/rsed3d/program_layout.h"
#include "../../guest/rsed3d/protocol.h"
#include <windows.h>
#include <wrl/client.h>
#ifdef RSE_WIN32_LAYER
#include "../../compat/enhance/d3d9.hpp"
#endif

class RseD3d {
#ifdef RSE_WIN32_LAYER
    // В нативном D3D7 копии RSE размещаются сверх видимых игре 64 МиБ.
    // Оставляем место для mip-уровней и буферов кадра помимо кеша апскейла.
    static constexpr unsigned resourceBudget = 256u << 20;
#else
    static constexpr unsigned resourceBudget = VbeDisplay::adapterBytes;
#endif
    template <class T> using Ref = Microsoft::WRL::ComPtr<T>;
    Ref<IDirect3D9Ex> api_;
    Ref<IDirect3DDevice9Ex> device_;
#ifdef RSE_WIN32_LAYER
    rse::enhance::Pass9 enhance_;
    unsigned maxFilter_{};
    bool mipLinear_{};
#endif
    Ref<IDirect3DStateBlock9> defaults_;
    Ref<IDirect3DSurface9> staging_, resolved_;
    std::array<Ref<IDirect3DTexture9>, textureSlots> textures_;
    std::array<Ref<IDirect3DQuery9>, gpuQueryLimit> queries_;
    HRESULT autoMip(std::span<const unsigned> words);
    HRESULT updateAutoMip(IDirect3DTexture9 *texture, const D3DSURFACE_DESC &desc, unsigned first,
                          unsigned rows, std::span<const unsigned> pixels);
    HRESULT gpuQuery(std::span<unsigned> data);
    struct Shape {
        Ref<IDirect3DCubeTexture9> cube;
        Ref<IDirect3DVolumeTexture9> volume;
        unsigned bytes{};
    };
    std::array<Shape, textureSlots> shapes_{};
    HRESULT shape(std::span<const unsigned> data);
    struct Program {
        Ref<IDirect3DVertexShader9> vertex;
        Ref<IDirect3DPixelShader9> pixel;
        Ref<IDirect3DVertexDeclaration9> layout, original;
        std::vector<D3DVERTEXELEMENT9> elements;
        std::array<unsigned, 16> streams{};
        unsigned step{};
    };
    std::array<Program, rse_program::slots> programs_{};
    std::array<Ref<IDirect3DStateBlock9>, blockLimit> blocks_;
    bool recording_{};
    HRESULT block(std::span<const unsigned> words);
    void clearBlocks();
    void clearPrograms();
    struct Scanout {
        std::vector<unsigned> pending;
        std::vector<BYTE> indices;
        std::array<unsigned, 256> colors{};
        unsigned width{}, height{}, bits{}, next{};
    } scanout_;
    HRESULT scanout(std::span<const unsigned> p, VgaPorts::GlFrame &frame);
    struct Depth {
        Ref<IDirect3DSurface9> surface;
        unsigned bytes{};
    };
    std::array<Depth, depthSlots> depth_{};
    unsigned activeDepth_{};
    D3DGAMMARAMP gamma_{};
    bool gammaActive_{};
    HRESULT depth(std::span<const unsigned> p);
    HRESULT targetRows(std::span<unsigned> p);
    HRESULT target(std::span<const unsigned> p);
    Ref<IDirect3DVertexBuffer9> instanceVertices_;
    Ref<IDirect3DIndexBuffer9> instanceIndices_;
    unsigned boundLayout_{};
    HRESULT processVertices(std::span<unsigned> packet);
    HRESULT instances(std::span<const unsigned> p);
    HRESULT program(std::span<unsigned> p);
    HRESULT constants(std::span<unsigned> p);
    unsigned width_{}, height_{}, stride_{}, allocated_{};
    HWND window_{};
    UINT adapter_{};
    void close();
    HRESULT open(unsigned width, unsigned height, unsigned samples, unsigned buffers);
    HRESULT configure(unsigned width, unsigned height, bool reset, unsigned samples, unsigned buffers);
    HRESULT capture();
    HRESULT rows(std::span<unsigned> words);
    Ref<IDirect3DSurface9> targetStaging_;
    HRESULT presentTarget(unsigned id, VgaPorts::GlFrame &frame);
    HRESULT present(VgaPorts::GlFrame &frame);
    HRESULT state(std::span<unsigned> words);
    HRESULT upload(std::span<const unsigned> data);

  public:
    /// Снимает привязки и освобождает окно на потоке vCPU.
    ~RseD3d() { close(); }
#ifdef RSE_WIN32_LAYER
    /// Открывает копию буфера только для запрошенной диагностики Win32.
    HRESULT readWindow(IDirect3DSurface9 **out) {
        if (!device_ || !out) return D3DERR_INVALIDCALL;
        const auto hr=capture();
        return FAILED(hr) ? hr : staging_.CopyTo(out);
    }
    /// Возможности последнего кадра для журнала Win32.
    unsigned runtimeFeatures() const { return enhance_.features(); }
    /// Применяет профиль до диагностического чтения и вывода кадра.
    HRESULT enhanceWindow() {
        return device_ ? enhance_.process(device_.Get(),rse::enhance::settings()) : D3DERR_INVALIDCALL;
    }
    /// Выводит кадр в окно Win32 без промежуточного чтения в память VMM.
    HRESULT presentWindow(HWND game) {
        if (!device_ || !IsWindow(game)) return D3DERR_INVALIDCALL;
        return device_->Present(nullptr,nullptr,game,nullptr);
    }
#endif
    /// Выполняет проверенную копию команды и возвращает гостю HRESULT.
    HRESULT execute(std::span<unsigned> data, VgaPorts::GlFrame &frame);
};
