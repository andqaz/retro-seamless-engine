/**
 * Транспорт Win32 для общей реализации D3D1–7. Клиент и HAL работают
 * в одном процессе. Портов и ожиданий виртуальной машины здесь нет.
 */
#pragma once
#include <intrin.h>
#include "../guest/rsegl/protocol.h"
/// Исполняет команду в текущем процессе и возвращает результат через заголовок.
void nativePacket(unsigned *packet);
/// Запоминает окно DirectDraw для вывода в естественном разрешении.
void nativeWindow(void *handle);
/// Возвращает логический режим DirectDraw с учётом широкого проецирования HAL.
void nativeDisplayMode(unsigned& w,unsigned& h);
#define __outbyte(port, op) ((void)(port), (void)(op))
#define __inbyte(port) ((void)(port), 0)
#define __indword(port) RGL_MAGIC
#define __outdword(port, address) nativePacket(reinterpret_cast<unsigned *>(address))
#define Direct3DCreate9 RseCreate9
#define _fltused rse_native_fltused
