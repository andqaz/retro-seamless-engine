/**
 * Адаптер Studio Source для общего ядра smooth. Читает индексы DX90 VTX
 * и диапазоны MDL, меняет только позиции, нормали и касательные в VVD.
 * Нумерация вершин, привязки костей, UV, анимации и LOD остаются исходными.
 */
#include "catalog.hpp"

namespace rse::skin {
namespace {
unsigned number(View bytes,size_t pos) { return read<uint32_t>(bytes,pos); }

/// Проверяет диапазон таблицы до обхода записей с относительными смещениями.
size_t table(View bytes,size_t base,size_t fieldOffset,size_t stride,unsigned expected) {
    check(number(bytes,base+fieldOffset)==expected && expected<=200000);
    auto start=base+number(bytes,base+fieldOffset+4);
    slice(bytes,start,stride*expected);
    return start;
}

void triangles(Surface& mesh,View index,size_t group,unsigned first,unsigned count) {
    const auto vertices=number(index,group),indices=number(index,group+8),strips=number(index,group+16);
    const auto v=table(index,group,0,9,vertices);
    const auto ix=table(index,group,8,2,indices);
    const auto list=table(index,group,16,27,strips);
    for(unsigned s=0;s<strips;++s) {
        const auto record=list+27*s;
        const auto n=number(index,record),offset=number(index,record+4);
        // Эта ветка читает только списки треугольников, без полос и рестартов.
        check(index[record+18]==1 && n%3==0 && offset<=indices && n<=indices-offset);
        check(mesh.faces.size()+n/3<=200000);
        for(unsigned k=0;k<n;k+=3) {
            Tri face{};
            for(unsigned j=0;j<3;++j) {
                auto local=read<uint16_t>(index,ix+2*(offset+k+j));
                check(local<vertices);
                auto id=read<uint16_t>(index,v+9*local+4);
                check(id<count);
                face[j]=first+id;
            }
            mesh.faces.push_back(face);
        }
    }
}

void topology(Surface& mesh,View mdl,View vtx) {
    auto bodies=number(mdl,232);
    check(bodies>0 && bodies<=256);
    auto body=table(mdl,0,232,16,bodies),vb=table(vtx,0,28,8,bodies);
    size_t budget=200000;
    for(unsigned b=0;b<bodies;++b,body+=16,vb+=8) {
        auto count=number(mdl,body+4);
        check(count<=budget);
        budget-=count;
        auto model=body+number(mdl,body+12);
        slice(mdl,model,size_t(count)*148);
        auto vm=table(vtx,vb,0,8,count);
        for(unsigned m=0;m<count;++m,model+=148,vm+=8) {
            const auto meshes=number(mdl,model+72),lods=number(vtx,vm);
            check(lods && lods<=8 && meshes<=budget);
            budget-=meshes;
            auto lod=table(vtx,vm,0,12,lods);
            auto part=table(mdl,model,72,116,meshes),vp=table(vtx,lod,0,9,meshes);
            const auto start=number(mdl,model+84);
            check(start%48==0 && start/48<=mesh.points.size());
            for(unsigned i=0;i<meshes;++i,part+=116,vp+=9) {
                const auto local=number(mdl,part+12),size=number(mdl,part+8);
                check(local<=mesh.points.size()-start/48 && size<=mesh.points.size()-start/48-local);
                const auto groups=number(vtx,vp);
                check(groups<=budget);
                budget-=groups;
                auto group=table(vtx,vp,0,25,groups);
                for(unsigned g=0;g<groups;++g,group+=25)
                    triangles(mesh,vtx,group,start/48+local,size);
            }
        }
    }
}

std::vector<Vec> normals(const Surface& mesh) {
    std::vector<Vec> result(mesh.points.size());
    for(auto face:mesh.faces) {
        auto a=mesh.points[face[0]];
        auto n=unit(cross(mesh.points[face[1]]-a,mesh.points[face[2]]-a));
        for(auto j:face) result[j]=result[j]+n;
    }
    return result;
}
}

/// Проверяет согласованность тройки. Возвращает число изменённых вершин.
/// При нарушении формата выбрасывает invalid_argument до публикации файла.
unsigned smoothSource(View mdl,View vtx,Bytes& vvd,int level) {
    check(level>=1 && level<=4);
    check(number(mdl,0)==0x54534449 && number(mdl,4)>=44 && number(mdl,4)<=49);
    check(number(vtx,0)==7 && number(vtx,16)==number(mdl,8));
    check(number(vvd,0)==0x56534449 && number(vvd,4)==4 && number(vvd,8)==number(mdl,8));
    // При наличии fixup-таблицы порядок вершин зависит от загружаемого LOD.
    check(number(vvd,48)==0 && number(vvd,12)==1 && number(vtx,20)==1);
    auto n=number(vvd,16),start=number(vvd,56),tangents=number(vvd,60);
    check(n>0 && n<=100000 && start>=64 && size_t(start)+48*n<=tangents);
    slice(vvd,tangents,16*n);
    Surface mesh;
    std::map<std::array<unsigned char,16>,unsigned> bindings;
    for(unsigned i=0;i<n;++i) {
        const auto pos=start+48*i;
        std::array<unsigned char,16> binding{};
        std::memcpy(binding.data(),vvd.data()+pos,16);
        check(binding[15]<=3);
        mesh.weights.push_back(bindings.try_emplace(binding,unsigned(bindings.size())).first->second);
        mesh.points.push_back(read<Vec>(vvd,pos+16));
    }
    topology(mesh,mdl,vtx);
    if(mesh.faces.empty()) return 0;
    auto output=smooth(mesh,0);
    const float factor=float(level)*.25f;
    for(unsigned i=0;i<n;++i)
        output.mesh.points[i]=mesh.points[i]+(output.mesh.points[i]-mesh.points[i])*factor;
    auto before=normals(mesh),after=normals(output.mesh);
    unsigned moved=0;
    for(unsigned i=0;i<n;++i) {
        const auto pos=start+48*i;
        if(length(output.mesh.points[i]-mesh.points[i])>1e-6f) {
            put(vvd,pos+16,output.mesh.points[i]);
            ++moved;
        }
        if(length(after[i]-before[i])<1e-6f) continue;
        // Сохраняем авторский наклон нормали и знак базиса нормал-мапы.
        auto normal=read<Vec>(vvd,pos+28),tangent=read<Vec>(vvd,tangents+16*i);
        const float sign=dot(normal,before[i])<0?-1.f:1.f;
        auto next=unit(normal+(unit(after[i])-unit(before[i]))*sign);
        auto axis=unit(tangent-next*dot(tangent,next));
        if(!(dot(next,normal)>=.95f && dot(axis,tangent)>=.9f)) continue;
        put(vvd,pos+28,next);
        put(vvd,tangents+16*i,axis);
    }
    return moved;
}
}
