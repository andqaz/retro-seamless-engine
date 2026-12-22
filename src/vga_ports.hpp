// Регистры стандартного VGA. Принимает обращения BIOS и драйвера через шину ISA.
#pragma once
#include <array>
#include <span>
#include <vector>
#include <cstdint>
#include "vbe_display.hpp"
#include "voodoo_device.hpp"

class VgaPorts {
public:
    // Отдельная поверхность полноэкранного OpenGL сохраняет рабочий стол VBE.
    struct GlFrame {
        std::vector<uint32_t> pixels;
        unsigned width{}, height{};
        uint64_t serial{};
        bool dialogVisible{};
        // Оконный вывод использует аппаратный указатель хоста. Автономный
        // стенд без окна продолжает компоновать его в буфер для проверки.
        bool separateCursor{};
        std::vector<uint32_t> cursor;
        bool active() const { return !dialogVisible && !pixels.empty(); }
    } gl;
    VbeDisplay vbe;
    VoodooDevice voodoo;
    /// Обслуживает байт регистров VSA через общие для BAR0 и BAR2 псевдонимы VGA.
    void vsaRegister(unsigned offset, uint8_t& byte, bool write);
    unsigned frameWidth() const {return gl.active()?gl.width:voodoo.active()?voodoo.width():(vbe.active()?vbe.width():640);}
    unsigned frameHeight() const {return gl.active()?gl.height:voodoo.active()?voodoo.height():(vbe.active()?vbe.height():480);}
    /// Прямое программирование VGA загрузчиком может не менять номер режима в BDA.
    bool graphicsScanout() const { return (graphics_[6] & 1) != 0 && (graphics_[5] & 0x40) != 0; }
    /// Собирает индексы цвета в кадр 640×480 для GDI. Размер проверен типом буфера.
    void scanIndexed(std::span<uint8_t,640*480> frame) const;
    /// Палитра VGA DAC, используемая в индексированном режиме VBE.
    const auto& palette() const {return palette_;}
    /// Устанавливает исходные маски плоскостей и стандартную палитру EGA.
    explicit VgaPorts(unsigned framebufferBytes = VbeDisplay::adapterBytes, bool s3 = false);
    /// Загружает палитру BIOS и при запросе очищает плоскости без тысяч выходов WHPX.
    void biosReset(bool clearPlanes);
    /// Читает порт VGA, включая состояние развёртки и очередной компонент ЦАП.
    uint8_t read(unsigned port);
    /// Записывает байт индекса, данных или палитры в порт VGA.
    void write(unsigned port, uint8_t value);
    /// Обслуживает байт в окне A0000h, с четырьмя плоскостями и защёлками VGA.
    void access(uint16_t offset, uint8_t& value, bool write);
    /// Возвращает цвет RGB пикселя для 16-цветного планарного режима.
    uint32_t pixel(unsigned x, unsigned y) const;
private:
    friend class MachineState;
    std::array<std::array<uint8_t,65536>,4> planes_{};
    std::array<uint8_t,4> latch_{};
    std::array<uint8_t, 256> sequencer_{}, graphics_{}, crt_{};
    std::array<uint8_t, 32> attributes_{};
    std::array<uint8_t, 768> palette_{};
    unsigned dacRead_{}, dacWrite_{};
    uint8_t seqIndex_{}, gfxIndex_{}, crtIndex_{}, attrIndex_{}, misc_{0x67}, mask_{255}, dacState_{};
    bool attrData_{};
    bool s3_{};
};
