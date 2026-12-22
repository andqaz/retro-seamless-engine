// Представляет PCI-ускоритель 3dfx Voodoo Graphics с FBI и одним текстурным блоком.
#pragma once
#include <cstdint>
#include <memory>
struct HWND__;
struct tagRECT;
class VoodooDevice {
  public:
#ifdef RSE_NATIVE
    VoodooDevice();
#endif
    static constexpr unsigned capacity = 16u << 20;
    static constexpr unsigned defaultBase = 0xd0000000;
    /// Освобождает ресурсы ускорителя при сбросе машины.
    ~VoodooDevice();
    /// Меняет параметры инициализации PCI и тактирование по записи DOS/Win9x.
    void configure(unsigned reg, uint8_t value);
    /// Выполняет чтение или запись байтов в регистры, LFB и текстурную память.
    void transfer(unsigned offset, uint8_t *data, unsigned count, bool write);
    /// Номер гостевого swap для измерения выдачи разных кадров окну хоста.
    uint64_t frameSerial() const { return frameSerial_; }
    bool active() const;
    unsigned width() const;
    unsigned height() const;
    /// Возвращает линейный RGB565-буфер и его шаг в пикселях для GDI.
    /// При переходе через границу видеопамяти требуется обычная попиксельная развёртка.
    const uint8_t* frontBuffer(unsigned& stridePixels) const;
    /// Выводит линейную страницу аппаратного SST без чтения в память CPU.
    bool present(HWND__* window, const tagRECT& bounds, const tagRECT& viewport) const;
    /// Преобразует пиксель текущего фронтального буфера из RGB565 в RGB888.
    uint32_t pixel(unsigned x, unsigned y) const;
    uint32_t base = defaultBase;
private:
#ifdef RSE_NATIVE
    struct Board;
    std::unique_ptr<Board> board_;
#endif
    uint64_t frameSerial_{};
    mutable unsigned scanOffset_{}, scanBytes_{};
};
