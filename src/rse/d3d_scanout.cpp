/**
 * Самостоятельный вывод DirectDraw в общую поверхность VMM.
 * Полосы собираются вне видимого кадра. Изменение палитры перекрашивает
 * сохранённые индексы без повторного чтения видеопамяти Windows 98.
 */
#include "d3d.hpp"
#include <cstring>

namespace {
unsigned expand565(unsigned value) {
    const unsigned rgb = ((value & 0xf800) << 8) | ((value & 0x07e0) << 5) | ((value & 31) << 3);
    return 0xff000000u | rgb | ((rgb >> 5) & 0x070007) | ((rgb >> 6) & 0x300);
}
} // namespace
HRESULT RseD3d::scanout(std::span<const unsigned> p, VgaPorts::GlFrame &frame) {
    auto &s = scanout_;
    if (p[0] == RD_2D_CLOSE) {
        if (p.size() != 1)
            return D3DERR_INVALIDCALL;
        if (s.width)
            frame.pixels.clear();
        frame.cursor.clear();
        s = {};
        return S_OK;
    }
    if (p[0] == RD_2D_PALETTE) {
        if (p.size() != 257)
            return D3DERR_INVALIDCALL;
        for (unsigned i = 0; i < 256; ++i)
            s.colors[i] = p[1 + i] | 0xff000000u;
        if (!s.indices.empty() && s.indices.size() == frame.pixels.size()) {
            for (size_t i = 0; i < s.indices.size(); ++i)
                frame.pixels[i] = s.colors[s.indices[i]];
            ++frame.serial;
        }
        return S_OK;
    }
    if (p.size() < 6)
        return D3DERR_INVALIDCALL;
    const unsigned w = p[1], h = p[2], bits = p[3], first = p[4], count = p[5];
    if (!w || w > screenExtent || !h || h > 1536 || (bits != 8 && bits != 16 && bits != 32) || first >= h || !count ||
        count > h - first)
        return D3DERR_INVALIDCALL;
    const unsigned pitch = (w * bits / 8 + 3) & ~3u;
    if (p.size() != 6 + count * pitch / 4)
        return D3DERR_INVALIDCALL;
    if (!first) {
        s.width = w;
        s.height = h;
        s.bits = bits;
        s.next = 0;
        s.pending.resize(w * h);
    }
    if (s.width != w || s.height != h || s.bits != bits || s.next != first)
        return D3DERR_INVALIDCALL;
    for (unsigned y = 0; y < count; ++y) {
        auto *dst = s.pending.data() + (h - 1 - first - y) * w;
        auto *src = p.data() + 6 + y * (pitch / 4);
        if (bits == 32)
            std::memcpy(dst, src, pitch);
        else if (bits == 16) {
            for (unsigned x = 0; x < w; ++x)
                dst[x] = expand565(src[x / 2] >> ((x & 1) * 16));
        } else {
            for (unsigned x = 0; x < w; ++x)
                dst[x] = reinterpret_cast<const BYTE *>(src)[x];
        }
    }
    s.next += count;
    if (s.next == h) {
        if (bits == 8) {
            s.indices.resize(w * h);
            for (size_t i = 0; i < s.pending.size(); ++i) {
                s.indices[i] = BYTE(s.pending[i]);
                s.pending[i] = s.colors[s.indices[i]];
            }
        } else
            s.indices.clear();
        frame.width = w;
        frame.height = h;
        frame.pixels.swap(s.pending);
        ++frame.serial;
        s.next = 0;
    }
    return S_OK;
}