/**
 * Декодирование локальных движений Studio v10 для проверки геометрии.
 * Читает встроенные последовательности с одним вариантом анимации.
 * Не зависит от названий объектов, карт и персонажей.
 */
#pragma once
#include "skin.hpp"

namespace rse::skin {
/// Преобразование точки из пространства кости в пространство модели.
struct StudioTransform {
    Vec x,y,z,offset;
    Vec rotate(Vec v)const{return x*v.x+y*v.y+z*v.z;}
    Vec apply(Vec v)const{return rotate(v)+offset;}
};
using StudioPose=std::vector<StudioTransform>;
/// Возвращает позу привязки и выборку движений. Повреждённые данные отклоняются.
std::vector<StudioPose> studioPoses(View data);
}
