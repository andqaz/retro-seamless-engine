/**
 * Неподвижные детали обстановки, подготовленные из геометрии BSP.
 * Читает локальную сетку один раз при смене уровня и рисует её в глубине мира.
 * Состояние OpenGL возвращается до прохода теней и интерфейса.
 */
#pragma once
#include <fstream>
#include <string>
#include <vector>
#include <cmath>

namespace rse::studio {
struct FixtureVertex {float xyz[3];unsigned char rgb[4];};
static_assert(sizeof(FixtureVertex)==16);

/// Отсутствие слоя означает, что карта использует собственную обстановку.
inline std::vector<FixtureVertex> readFixtures(const std::string& name){
    if(name.empty() || name.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-")!=std::string::npos)
        return {};
    std::ifstream stream(modPath()/"maps"/(name+".rsemesh"),std::ios::binary|std::ios::ate);
    if(!stream)return {};
    const auto length=static_cast<std::streamoff>(stream.tellg());
    if(length<=0 || length>8388608 || length%48)return {};
    std::vector<FixtureVertex> mesh(static_cast<size_t>(length)/sizeof(FixtureVertex));
    if(!stream.seekg(0).read(reinterpret_cast<char*>(mesh.data()),length))return {};
    for(const auto& v:mesh)for(const float x:v.xyz)if(!(std::abs(x)<32768))return {};
    return mesh;
}

/// Выводит треугольники активного уровня с проверкой глубины и отсечением дальних объектов.
inline void drawFixtures(const char* map){
    static thread_local std::string current;
    static thread_local std::vector<FixtureVertex> mesh;
    static thread_local float lo[3],hi[3];
    if(current!=map){
        current=map;
        mesh=readFixtures(std::filesystem::path(current).stem().string());
        if(!mesh.empty()){
            for(int i=0;i<3;++i)lo[i]=hi[i]=mesh.front().xyz[i];
            for(const auto& vertex:mesh)for(int i=0;i<3;++i){
                lo[i]=(std::min)(lo[i],vertex.xyz[i]);
                hi[i]=(std::max)(hi[i],vertex.xyz[i]);
            }
        }
    }
    if(mesh.empty())return;
    float matrix[16]{};
    glGetFloatv(GL_MODELVIEW_MATRIX,matrix);
    // При повороте к противоположной стене первая вершина может быть за камерой.
    float nearest=-matrix[14],farthest=nearest;
    for(int i=0;i<3;++i){
        const float z=-matrix[4*i+2];
        nearest+=z*(z>0?lo[i]:hi[i]);
        farthest+=z*(z>0?hi[i]:lo[i]);
    }
    if(farthest<0 || nearest>950)return;
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT|GL_TEXTURE_BIT);
    glDisable(GL_TEXTURE_2D);glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);
    glDisable(GL_ALPHA_TEST);glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);
    glBegin(GL_TRIANGLES);
    for(const auto& v:mesh){glColor3ubv(v.rgb);glVertex3fv(v.xyz);}
    glEnd();
    glPopAttrib();
}
}
