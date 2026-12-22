/**
 * Очередь команд сцены Direct3D 8/9 для транспорта WHPX.
 * Собственная область с выравниванием на страницу оставляет основной
 * пакет свободным для геометрии и синхронных ответов устройства.
 */
#pragma once
#include "client.hpp"

class SceneBatch {
    unsigned *words;
    unsigned used, commands;
    bool enabled, recording;

public:
    /// Отслеживает успешные переходы HAL. Старый VMM отклонит пробную серию.
    void completed(const unsigned *args, HRESULT hr) {
        if (FAILED(hr)) return;
        switch (args[0]) {
        case RD_BATCH:
            if (!words)
                words = static_cast<unsigned *>(VirtualAlloc(nullptr, (batchWords + 6) * 4,
                                                           MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
            enabled = words != nullptr;
            break;
        case RD_CLOSE:
        case RD_OPEN:
            enabled = false;
            recording = false;
            break;
        case RD_BLOCK:
            if (args[1] == unsigned(BlockOp::Begin)) recording = true;
            if (args[1] == unsigned(BlockOp::End)) recording = false;
            break;
        }
    }

    /// Пропускает неподдерживаемые ключи через синхронную проверку HAL.
    bool accepts(const unsigned *a, unsigned size, const void *data) const {
        if (!enabled || recording || !inScene() || size > batchWords - 2 || !batchOperation(a[0]))
            return false;
        switch (a[0]) {
        case RD_LIGHT: {
            const auto *light = static_cast<const D3DLIGHT9 *>(data);
            return a[1] < maxLights && light && light->Type >= D3DLIGHT_POINT &&
                   light->Type <= D3DLIGHT_DIRECTIONAL;
        }
        case RD_ENABLE_LIGHT: return a[1] < maxLights;
        case RD_FVF: return vertexBytes(a[1]) != 0;
        case RD_RENDER: return a[1] <= D3DRS_BLENDOPALPHA;
        case RD_SAMPLER: return a[1] < 8 && a[2] <= D3DSAMP_DMAPOFFSET;
        case RD_STAGE: return a[1] < 8 && a[2] <= D3DTSS_CONSTANT;
        case RD_TRANSFORM:
            return a[1] == D3DTS_VIEW || a[1] == D3DTS_PROJECTION ||
                   (a[1] >= D3DTS_TEXTURE0 && a[1] <= D3DTS_TEXTURE7) ||
                   (a[1] >= D3DTS_WORLD && a[1] <= 511);
        default: return true;
        }
    }

    /// Передаёт накопленные команды до чтения состояния или смены ресурса.
    /// Возвращает первую ошибку HAL без повторного исполнения серии.
    HRESULT flush() {
        if (!commands) return S_OK;
        words[0] = RGL_MAGIC;
        words[1] = used;
        words[2] = 0;
        words[4] = RGL_D3D9;
        words[5] = used - 6;
        words[6] = RD_BATCH;
        commands = 0;
        __outdword(RGL_PORT, (unsigned)words);
        const volatile unsigned *reply = words;
        return reply[2] ? HRESULT(reply[3]) : D3DERR_DEVICELOST;
    }

    /// Копирует данные до возврата приложению, включая изменяемые вершины UP.
    HRESULT append(const unsigned *args, unsigned count, const void *data, unsigned bytes) {
        const unsigned size = count + bytes / 4;
        if (commands && (commands == batchLimit || used + 1 + size > batchWords + 6)) {
            const auto hr = flush();
            if (FAILED(hr)) return hr;
        }
        if (!commands) used = 7;
        words[used++] = size;
        __movsb((BYTE *)(words + used), (const BYTE *)args, count * 4);
        if (bytes) __movsb((BYTE *)(words + used + count), (const BYTE *)data, bytes);
        used += size;
        ++commands;
        return S_OK;
    }

    /// Освобождает страницы при выгрузке DLL.
    void release() {
        if (words) VirtualFree(words, 0, MEM_RELEASE);
        words = nullptr;
        enabled = false;
        commands = 0;
    }
};
