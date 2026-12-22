// Регистры DISPI, видеопамять и развёртка VBE для VGA BIOS и Win9x.
#pragma once
#include <array>
#include "vsa_ddc.hpp"
#include <cstdint>
#include <memory>

class VbeDisplay {
  public:
#ifdef RSE_NATIVE
    static constexpr unsigned adapterBytes = 64u << 20;
#else
    static constexpr unsigned adapterBytes = 16u << 20;
#endif
    const unsigned capacity;
    static constexpr unsigned defaultBase = 0xe0000000;
    /// Выделяет выровненную память, пригодную для отображения WHPX.
    explicit VbeDisplay(unsigned bytes = adapterBytes);
    /// Обслуживает индекс и данные DISPI на портах 1CEh/1CFh.
    void write(unsigned port, uint16_t value);
    unsigned read(unsigned port, unsigned width) const;
    /// Начало тайлового окна BAR1 и трансляция адресов CPU в память чипа.
    unsigned tiledBegin() const;
    uint64_t translateLfb(unsigned offset) const;
    /// Обслуживает регистры линейной развёртки VSA-100 через BAR0.
    void vsaDisplayByte(unsigned offset, uint8_t& value, bool write);
    bool active() const {
        return nativeDesktop() || (regs_[4] & 1) != 0;
    }
    bool wideDac() const {
        return nativeDesktop() || (regs_[4] & 0x20) != 0;
    }
    unsigned width() const {
        return nativeDesktop() ? nativeSize_&0xfff : regs_[1];
    }
    unsigned height() const {
        return nativeDesktop() ? (nativeSize_>>12)&0xfff : regs_[2];
    }
    uint8_t *data() {
        return memory_.get();
    }
    /// Возвращает начало видимого кадра с шагом DIB или nullptr для иных развёрток.
    const uint8_t* packedFrame() const;
    /// Глубина цвета текущего режима DISPI в битах.
    unsigned bitsPerPixel() const {return nativeDesktop() ? 8*(((nativeConfig_>>18)&3)+1) : regs_[3];}
    /// Копирует байт окна A000 с учётом номера банка.
    void bankAccess(uint16_t offset, uint8_t &value, bool write);
    /// Декодирует видимый пиксель с учётом виртуального шага и смещения.
    uint32_t pixel(unsigned x, unsigned y, const std::array<uint8_t, 768> &dac) const;

  private:
    friend class MachineState;
    struct Free {
        void operator()(uint8_t *p) const;
    };
    std::unique_ptr<uint8_t, Free> memory_;
    std::array<uint16_t, 11> regs_{0xb0c5, 640, 480, 8, 0, 0, 640};
    uint16_t index_{};
    unsigned stride() const;
    bool nativeDesktop() const;
    // VSA-100 использует четыре либо восемь микросхем SDRAM по 8 МиБ.
    uint32_t dramInit0_=3u<<27,dramInit1_=1u<<30;
    std::array<uint32_t,64> initRegs_{};
    VsaDdc ddc_;
    uint32_t tileControl_=0x1fff;
    uint32_t nativeConfig_{},nativeSize_{},nativeStart_{},nativeStride_{};
};
