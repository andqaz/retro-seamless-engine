/**
 * Интерфейс рендереров Quake к общему расчёту проекций RSE.
 * Вызовы последовательны в потоке отрисовки. Карта загружается до первого кадра.
 */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/** Направление к лампе в мировых координатах на единицу высоты. */
typedef struct { float x,y,alpha; } RseRay;
/** Видимая светящаяся область в осях камеры, расстояния в радиусах. */
typedef struct {float x,y,z,strength,r,g,b;} RseOrb;
/** Задаёт ортонормированный базис камеры и углы обзора в градусах. */
void RseView(const float* eye,const float* forward,const float* right,const float* up,float fx,float fy);
/** Добавляет кратковременную лампу в текущий вид до финального прохода. */
void RseEmitter(const float* origin,float radius,const float* rgb);
/** Передаёт до четырёх областей финальному проходу и сбрасывает список кадра. */
int RseVolumes(RseOrb* out,float* tangent);
/** Копирует проверенную BSP. Ошибка отключает расчёт до следующей карты. */
void RseMap(const void* bytes,int length);
/** Начинает расчёт освещённости около точки в мировых координатах. */
void RseIrradiance(const float* origin);
/** Включает в оценку динамическую вспышку движка. */
void RseFlash(const float* position,float radius,const float* color);
/** Записывает усиление RGB и главное направление при наличии света. */
int RseResolve(float* tint,float* dir);
/** Начинает расчёт для центра модели. Передаётся высота центра над полом. */
void RseBegin(const float* center,float height);
/** Добавляет источник текущего кадра с радиусом в единицах карты. */
void RseDynamic(const float* position,float radius,const float* rgb);
/** Изменяет яркость переключаемой группы до вызова RseRays. */
void RseStyle(unsigned index,float brightness);
/** Возвращает массив видимых проекций до следующего вызова RseBegin. */
int RseRays(const RseRay** rays);
#ifdef __cplusplus
}
#endif
