/**
 * Композиция курсора Direct3D на готовой развёртке RSE.
 * Не затрагивает задние буферы, текстуры, глубину и состояние устройства.
 */
#pragma once
#include "../../guest/rsed3d/protocol.h"
#include "../vga_ports.hpp"
#include <span>

namespace rse_cursor {
/// Проверяет размеры до умножения и чтения переданных гостем пикселей.
inline bool valid(std::span<const unsigned> packet) {
    const bool extended = !packet.empty() && (packet[0] == RD_CURSOR_PRESENT || systemCursorPacket(packet[0]));
    const unsigned header = extended ? 7 : 5;
    return packet.size() >= header && (!extended || (packet[5]<packet[3] && packet[6]<packet[4])) && packet[3] && packet[4] &&
           packet[3] <= cursorExtent && packet[4] <= cursorExtent &&
           packet.size() == header + packet[3] * packet[4];
}

/// Накладывает проверенный ARGB-спрайт с учётом перевёрнутой оси Y в GlFrame.
inline void compose(VgaPorts::GlFrame &frame, std::span<const unsigned> packet) {
    const auto left = static_cast<int>(packet[1]);
    const auto top = static_cast<int>(packet[2]);
    for (unsigned y = 0; y < packet[4]; ++y) {
        const auto row = static_cast<int64_t>(top) + y;
        if (row < 0 || row >= frame.height)
            continue;
        for (unsigned x = 0; x < packet[3]; ++x) {
            const auto column = static_cast<int64_t>(left) + x;
            if (column < 0 || column >= frame.width)
                continue;
            const unsigned src = packet[(packet[0]==RD_PRESENT ? 5 : 7) + y * packet[3] + x];
            const unsigned alpha = src >> 24;
            auto &dst = frame.pixels[(frame.height - 1 - row) * frame.width + column];
            if (!alpha) {
                if (systemCursorPacket(packet[0]))
                    dst ^= src;
                continue;
            }
            unsigned color = 0xff000000;
            for (unsigned shift = 0; shift < 24; shift += 8) {
                const auto a = (src >> shift) & 255;
                const auto b = (dst >> shift) & 255;
                color |= ((a * alpha + b * (255 - alpha) + 127) / 255) << shift;
            }
            dst = color;
        }
    }
}
} // namespace rse_cursor
