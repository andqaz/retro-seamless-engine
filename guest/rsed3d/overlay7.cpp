/**
 * Оверлей DirectDraw для автономного режима 2D. Хранит одну привязку на
 * адаптер, смешивает строки в выходном пакете и сохраняет страницы Flip.
 * Ссылки на поверхности невладеющие, отвязка выполняется до Surface::close.
 */
#include "yuv_overlay.hpp"

namespace rse7 {
namespace {
HRESULT publish(Draw *draw, const Overlay &next) {
    auto *front = draw->primary;
    if (!front || active || front->locked || (next.source && next.source->locked))
        return DDERR_SURFACEBUSY;
    const auto previous = draw->overlay;
    draw->overlay = next;
    auto hr = changed(front);
    if (FAILED(hr))
        draw->overlay = previous;
    return hr;
}
// Максимальный размер исключает переполнение при масштабировании
// координат в 32-битном клиенте без деления 64-битных чисел через CRT.
bool destination(const RECT &r) {
    constexpr unsigned limit = 65535;
    return r.left < r.right && r.top < r.bottom &&
           unsigned(r.right) - unsigned(r.left) <= limit &&
           unsigned(r.bottom) - unsigned(r.top) <= limit;
}
bool ordered(const DDCOLORKEY &key) {
    return key.dwColorSpaceLowValue <= key.dwColorSpaceHighValue;
}
} // namespace

HRESULT updateOverlay(Surface *s, const RECT *from, Surface *dst, const RECT *to, DWORD flags,
                      const DDOVERLAYFX *fx) {
    if (!(s->caps & DDSCAPS_OVERLAY) || (s->caps & DDSCAPS_BACKBUFFER))
        return DDERR_NOTAOVERLAYSURFACE;
    auto *draw = s->draw;
    const auto visible = draw->overlay.source;
    constexpr DWORD srcKeys = DDOVER_KEYSRC | DDOVER_KEYSRCOVERRIDE;
    constexpr DWORD dstKeys = DDOVER_KEYDEST | DDOVER_KEYDESTOVERRIDE;
    if (flags & ~(srcKeys | dstKeys | alphaFlags | DDOVER_SHOW | DDOVER_HIDE))
        return DDERR_UNSUPPORTED;
    if (flags & DDOVER_HIDE) {
        if (flags != DDOVER_HIDE)
            return DDERR_INVALIDPARAMS;
        auto hidden = draw->overlay;
        hidden.source = nullptr;
        return visible == s ? publish(draw, hidden) : DD_OK;
    }
    if (!dst || dst != draw->primary)
        return DDERR_NOOVERLAYDEST;
    if (visible && visible != s)
        return DDERR_OUTOFCAPS;
    if (!visible && !(flags & DDOVER_SHOW))
        return DDERR_OVERLAYNOTVISIBLE;
    const bool argb = (s->format.dwFlags & DDPF_ALPHAPIXELS) && !(s->format.dwFlags & DDPF_FOURCC) &&
                      s->format.dwRGBBitCount != 8;
    if ((flags & DDOVER_ALPHASRC) && !argb)
        return DDERR_NOALPHAHW;
    if (s->format.dwFlags & DDPF_FOURCC) {
        if ((flags & srcKeys) || dst->format.dwRGBBitCount == 8)
            return DDERR_UNSUPPORTED;
    } else if (!argb && dst->format.dwRGBBitCount != s->format.dwRGBBitCount)
        return DDERR_INVALIDPIXELFORMAT;
    if ((flags & srcKeys) == srcKeys || (flags & dstKeys) == dstKeys)
        return DDERR_INVALIDPARAMS;
    if ((flags & (DDOVER_KEYSRCOVERRIDE | DDOVER_KEYDESTOVERRIDE)) && (!fx || fx->dwSize != sizeof(*fx)))
        return DDERR_INVALIDPARAMS;
    if (((flags & DDOVER_KEYSRC) && !(s->keys & DDCKEY_SRCOVERLAY)) ||
        ((flags & DDOVER_KEYDEST) && !(dst->keys & DDCKEY_DESTOVERLAY)))
        return DDERR_NOCOLORKEY;
    Overlay next{s, from ? *from : full(s), to ? *to : full(dst), flags, {}, {}, 255};
    const auto hr = overlayWeight(flags, fx, dst->format.dwRGBBitCount, next.weight);
    if (FAILED(hr)) return hr;
    if (!valid(s, next.from) || !destination(next.to))
        return DDERR_INVALIDRECT;
    if (flags & DDOVER_KEYSRCOVERRIDE)
        next.skip = fx->dckSrcColorkey;
    if (flags & DDOVER_KEYDESTOVERRIDE)
        next.accept = fx->dckDestColorkey;
    if (!ordered(next.skip) || !ordered(next.accept))
        return DDERR_INVALIDPARAMS;
    return publish(draw, next);
}

HRESULT moveOverlay(Surface *s, LONG x, LONG y) {
    if (!(s->caps & DDSCAPS_OVERLAY))
        return DDERR_NOTAOVERLAYSURFACE;
    auto next = s->draw->overlay;
    if (next.source != s)
        return DDERR_OVERLAYNOTVISIBLE;
    const LONG w = next.to.right - next.to.left, h = next.to.bottom - next.to.top;
    if (x > LONG_MAX - w || y > LONG_MAX - h)
        return DDERR_INVALIDPOSITION;
    next.to = {x, y, x + w, y + h};
    return publish(s->draw, next);
}

void detachOverlay(Surface *s) {
    auto *draw = s->draw;
    if (s == draw->primary)
        draw->overlay.source = nullptr;
    else if (draw->overlay.source == s) {
        draw->overlay.source = nullptr;
        // Release не возвращает HRESULT. Если приложение читает фон, удаляем
        // слой при Unlock, даже когда поверхность открыта только для чтения.
        if (draw->primary->locked)
            draw->primary->refreshOnUnlock = true;
        else
            changed(draw->primary);
    }
}

void composeOverlay(const Overlay &layer, Surface *front, BYTE *out, unsigned y, const RECT &clip) {
    const auto *src = layer.source;
    const auto &a = layer.to, &b = layer.from;
    const auto unit = front->format.dwRGBBitCount / 8;
    const auto *skip = layer.flags & DDOVER_KEYSRCOVERRIDE ? &layer.skip
                       : (layer.flags & DDOVER_KEYSRC) && (src->keys & DDCKEY_SRCOVERLAY)
                           ? &src->overlaySourceKey
                           : nullptr;
    const auto *accept = layer.flags & DDOVER_KEYDESTOVERRIDE ? &layer.accept
                         : (layer.flags & DDOVER_KEYDEST) && (front->keys & DDCKEY_DESTOVERLAY)
                             ? &front->overlayDestKey
                             : nullptr;
    // Отсекаем только запись. Выборка сохраняет исходную фазу масштаба
    // при отрицательном начале, неполной строке и переходе между пакетами.
    const LONG left = max(clip.left, a.left), right = min(clip.right, a.right);
    const LONG top = max(clip.top, a.top), bottom = min(clip.bottom, a.bottom);
    if (left >= right || top >= bottom)
        return;
    const unsigned visible = right - left, offset = left - a.left, width = a.right - a.left;
    for (LONG line = top; line < bottom; ++line) {
        const auto sy = b.top + (line - a.top) * (b.bottom - b.top) / (a.bottom - a.top);
        auto *dst = out + (line - y) * front->pitch + left * unit;
        const auto *input = src->data + sy * src->pitch;
        if (src->format.dwFlags & DDPF_FOURCC) {
            if (unit == 2)
                yuv::drawRow<WORD>(dst, input, b, visible, src->format.dwFourCC, accept, offset, width, layer.weight);
            else
                yuv::drawRow<DWORD>(dst, input, b, visible, src->format.dwFourCC, accept, offset, width, layer.weight);
        } else if (src->format.dwFlags & DDPF_ALPHAPIXELS) {
            if (unit == 2)
                argbRow<WORD>(dst, input, layer, visible, offset, width, skip, accept);
            else
                argbRow<DWORD>(dst, input, layer, visible, offset, width, skip, accept);
        } else
            blitRow(dst, input + b.left * unit, visible, b.right - b.left, unit, skip, accept, offset, width, layer.weight);
    }
}
} // namespace rse7
