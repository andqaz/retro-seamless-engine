/**
 * Подготовка старых карт цвета в GPU-кеше. В совместимом контексте
 * обрабатываются только повторяемые RGBA8 с готовыми mip-уровнями.
 * Идентификатор объекта и нормализованные UV остаются прежними.
 */
#define NOMINMAX
#include "material_gl.hpp"
#include "gl_surface.hpp"
#include "material_network.hpp"
#include "scale4_gl.hpp"
#include "settings.hpp"
#include "../frame_clock.hpp"
#include "scale4_core.hpp"
#include <algorithm>
#ifdef RSE_ATLAS_RGB
#include "atlas_rgb.hpp"
#endif

namespace rse::material {
namespace {
using namespace rse::surface;
constexpr unsigned limit=4096, pixelBudget=32*1024;
constexpr int extent=1024;
// Studio может показать нового персонажа после завершения обхода мира.
// В очередь попадают только новые пары идентификатор–размер.
struct CharacterQueue {
    unsigned size[limit]{},ids[limit]{},count{};
    bool pending[limit]{};
};
thread_local CharacterQueue characters;

struct Cache {
    HGLRC owner{};
    Functions gl{};
    GLuint program{},fbo{},scratch{},predictions{};
    GLint predictOnly=-1;
    void (WINAPI *generate)(GLenum){};
    GLuint superProgram{},scaleTable{};
    GLint predict4=-1;
    unsigned highPixels{},highCount{};
    unsigned cursor=1;
    unsigned dimensions[limit]{};
#ifdef RSE_ATLAS_RGB
    uintptr_t fullColor[limit]{};
    unsigned colors{};
#endif
    bool restoredSkin[limit]{};
    bool neural{},wide{};
    GLuint table{};
    unsigned processed{},skins{};
    bool characterMode{};
    GLint characterUniform=-1,coefficientLocation=-1;
    void (WINAPI *upload)(GLint,GLsizei,const GLfloat*){};
    void selectNetwork(bool character){
        if(characterMode==character)return;
        characterMode=character;
        const auto& params=character?network::characterWeights:network::weights;
        if(character || !wide)upload(coefficientLocation,GLsizei(params.size()/4),params.data());
        gl.integer(characterUniform,character);
    }
    bool compile(bool useNetwork) {
        const char* vertex="#version 130\nvoid main(){gl_Position=gl_Vertex;}";
        const char* prefix=wide?"#version 130\n#define RSE_WORLD_NET\n#define RSE_WIDE_NET\n":useNetwork?"#version 130\n#define RSE_WORLD_NET\n":"#version 130\n";
        const char* fragment=
#include "material_gl.inc"
        ;
        program=gl.program();
        for(auto src:{vertex,fragment}){
            auto shader=gl.create(src==vertex?0x8B31:0x8B30);
            const char* parts[]={prefix,src};
            if(src==vertex)gl.source(shader,1,&src,nullptr);
            else gl.source(shader,2,parts,nullptr);
            gl.compile(shader);
            gl.add(program,shader);
            gl.erase(shader);
        }
        gl.link(program);
        GLint linked{};
        gl.query(program,0x8B82,&linked);
        if(!linked)return false;
        if(!useNetwork)return true;
        characterUniform=gl.location(program,"characterMode");
        coefficientLocation=gl.location(program,"coefficients[0]");
        if(characterUniform<0 || coefficientLocation<0 || !resolve(upload,"glUniform4fv"))return false;
        gl.use(program);
        if(wide){
            // 83 × 27 векторов хранятся независимо от лимита uniform в старых драйверах.
            static_assert(network::wideWeights.size()==83*27*4);
            gl.integer(gl.location(program,"wideTable"),2);
            glGenTextures(1,&table);
            glBindTexture(GL_TEXTURE_2D,table);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D,0,0x8814,83,27,0,GL_RGBA,GL_FLOAT,network::wideWeights.data());
            GLint width{};
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            if(width!=83)return false;
        }
        characterMode=true;
        selectNetwork(false);
        return true;
    }
    // Временная карта фаз общая для всех текстур контекста (2 МиБ).
    bool prepareNetwork(){
        if(!compile(true))return false;
        predictOnly=gl.location(program,"predictOnly");
        if(predictOnly<0)return false;
        gl.integer(gl.location(program,"predictions"),1);
        glGenTextures(1,&predictions);
        glBindTexture(GL_TEXTURE_2D,predictions);
        constexpr GLenum rgba16f=0x881A;
        glTexImage2D(GL_TEXTURE_2D,0,rgba16f,extent/2,extent/2,0,GL_RGBA,GL_FLOAT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        gl.attach(framebuffer,color,GL_TEXTURE_2D,predictions,0);
        return gl.status(framebuffer)==ready;
    }
    void initScale4(){
        const char* vertex="#version 130\nvoid main(){gl_Position=gl_Vertex;}";
        const char* fragment=
#include "scale4_gl.inc"
        ;
        const GLuint candidate=gl.program();
        for(auto source:{vertex,fragment}){
            auto shader=gl.create(source==vertex?0x8B31:0x8B30);
            gl.source(shader,1,&source,nullptr);
            gl.compile(shader);
            gl.add(candidate,shader);
            gl.erase(shader);
        }
        gl.link(candidate);
        GLint linked{};
        gl.query(candidate,0x8B82,&linked);
        if(!linked){gl.discard(candidate);return;}
        gl.use(candidate);
        auto weights=scale4::coefficients();
        static_assert(weights.size()==12*251*4);
        gl.integer(gl.location(candidate,"scaleTable"),2);
        glGenTextures(1,&scaleTable);
        glBindTexture(GL_TEXTURE_2D,scaleTable);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D,0,0x8814,12,251,0,GL_RGBA,GL_FLOAT,weights.data());
        gl.integer(gl.location(candidate,"sourceMap"),0);
        gl.integer(gl.location(candidate,"predictions"),1);
        predict4=gl.location(candidate,"predict");
        superProgram=candidate;
    }
    bool upscale4(int w,int h){
        if(enhance::surfaceCNN() && scale4::enlargeBound()){
            generate(GL_TEXTURE_2D);
            return true;
        }
        gl.use(superProgram);
        gl.integer(gl.location(superProgram,"cleanFabric"),enhance::texturesOnly);
        gl.active(unit0+2);
        glBindTexture(GL_TEXTURE_2D,scaleTable);
        gl.active(unit0+1);
        glBindTexture(GL_TEXTURE_2D,0);
        gl.active(unit0);
        gl.attach(framebuffer,color,GL_TEXTURE_2D,predictions,0);
        gl.integer(predict4,1);
        glViewport(0,0,2*w,2*h);
        quad();
        gl.attach(framebuffer,color,GL_TEXTURE_2D,scratch,0);
        gl.active(unit0+1);
        glBindTexture(GL_TEXTURE_2D,predictions);
        gl.active(unit0);
        gl.integer(predict4,0);
        glViewport(0,0,4*w,4*h);
        quad();
        gl.active(unit0+2);
        glBindTexture(GL_TEXTURE_2D,table);
        gl.active(unit0);
        gl.use(program);
        glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,0,0,4*w,4*h,0);
        GLint width{};
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
        if(width!=4*w)return false;
        generate(GL_TEXTURE_2D);
        return true;
    }
    bool init() {
        auto version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if(!version || version[0]<'3' || !gl.load() || !resolve(generate,"glGenerateMipmap"))return false;
        State state(gl);
        gl.gen(1,&fbo);
        gl.bind(framebuffer,fbo);
        gl.active(unit0);
        GLint capacity{};
        glGetIntegerv(0x8B49,&capacity);
        wide=capacity>=int(network::weights.size())+32;
        neural=capacity>=int(network::weights.size())+32 && prepareNetwork();
        if(wide && !neural){
            gl.use(0);
            if(program)gl.discard(program);
            program=0;
            if(table)glDeleteTextures(1,&table);
            table=0;
            wide=false;
            neural=prepareNetwork();
        }
        if(!neural){
            if(predictions){
                gl.attach(framebuffer,color,GL_TEXTURE_2D,0,0);
                glDeleteTextures(1,&predictions);
                predictions=0;
            }
            if(program)gl.discard(program);
            if(!compile(false))return false;
        }
        // Явный выбор 2× оставляет старый путь для сравнения качества и памяти.
        char factor[8]{};
        bool onlyTwo=GetEnvironmentVariableA("RSE_UPSCALE",factor,sizeof(factor))==1 && factor[0]=='2';
        if(neural && wide && !onlyTwo)initScale4();
        glGenTextures(1,&scratch);
        glBindTexture(GL_TEXTURE_2D,scratch);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,extent,extent,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        gl.attach(framebuffer,color,GL_TEXTURE_2D,scratch,0);
        return gl.status(framebuffer)==ready;
    }
#ifdef RSE_DETAIL_ATLAS
    unsigned extraUsed{},fineSkins{};
#endif
    // Один шаг сети сохраняет UV, записывает только уровень ноль и заново
    // строит mip-цепочку до следующего чтения в том же контексте.
    static constexpr GLenum baseLevel=0x813C;
    bool upscale(int w,int h,bool character,bool late,bool refine=false){
        if(neural){
            selectNetwork(character);
            // Повторный проход использует те же веса, но иной профиль
            // смешивания, чтобы не удваивать усиление на коже.
            if(refine)gl.integer(characterUniform,2);
            gl.active(unit0+1);
            glBindTexture(GL_TEXTURE_2D,0);
            gl.active(unit0);
            gl.attach(framebuffer,color,GL_TEXTURE_2D,predictions,0);
            gl.integer(predictOnly,1);
            glViewport(0,0,w,h);
            quad();
            gl.attach(framebuffer,color,GL_TEXTURE_2D,scratch,0);
            gl.active(unit0+1);
            glBindTexture(GL_TEXTURE_2D,predictions);
            gl.active(unit0);
            gl.integer(predictOnly,0);
        }
        glViewport(0,0,2*w,2*h);
        quad();
        if(refine)gl.integer(characterUniform,1);
        if(late)glTexParameteri(GL_TEXTURE_2D,baseLevel,0);
        glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,0,0,2*w,2*h,0);
        GLint width{},height{};
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
        if(width!=2*w || height!=2*h)return false;
        generate(GL_TEXTURE_2D);
        return true;
    }
    // Пропускаем динамические карты света, интерфейс и ранее подготовленные размеры.
    unsigned update(GLuint id,bool requested=false) {
        if(id==scaleTable || id==table || id==scratch || id==predictions || !glIsTexture(id))return 0;
        glBindTexture(GL_TEXTURE_2D,id);
        auto size=[](int level,GLenum key){
            GLint v{};
            glGetTexLevelParameteriv(GL_TEXTURE_2D,level,key,&v);
            return v;
        };
        auto param=[](GLenum key){
            GLint v{};
            glGetTexParameteriv(GL_TEXTURE_2D,key,&v);
            return v;
        };
        int w=size(0,GL_TEXTURE_WIDTH),h=size(0,GL_TEXTURE_HEIGHT);
        if(w<16 || h<16 || w>extent || h>extent)return 0;
        bool cached=dimensions[id]==unsigned(w*2048+h);
        const unsigned original=characters.size[id];
        bool late=requested && neural && cached && !restoredSkin[id] && !(w%2 || h%2) &&
                  original==unsigned(w/2*2048+h/2);
        if(cached && !late)return 0;
        bool character=neural && (late || original==unsigned(w*2048+h));
        if(requested && !character)return 0;
        const auto format=size(0,GL_TEXTURE_INTERNAL_FORMAT);
        if((format!=GL_RGBA8 && format!=GL_RGB8) || size(2,GL_TEXTURE_WIDTH)!=w/4 ||
           param(GL_TEXTURE_WRAP_S)!=GL_REPEAT || param(GL_TEXTURE_WRAP_T)!=GL_REPEAT ||
           (param(GL_TEXTURE_MIN_FILTER)!=GL_LINEAR_MIPMAP_LINEAR && param(GL_TEXTURE_MIN_FILTER)!=GL_LINEAR_MIPMAP_NEAREST))return 0;
        // При позднем появлении используем первый mip предыдущего прохода.
        // Берём исходный масштаб, прежде чем применять сеть персонажей.

        if(!late && (w>extent/2 || h>extent/2))return 0;
        if(late){
            if(param(baseLevel)!=0 || size(1,GL_TEXTURE_WIDTH)!=w/2 || size(1,GL_TEXTURE_HEIGHT)!=h/2)return 0;
            w/=2;h/=2;
            glTexParameteri(GL_TEXTURE_2D,baseLevel,1);
        }
        unsigned cost=unsigned(w*h);
        // До 128 МиБ дополнительных уровней, остальным остаётся прежний путь.
        constexpr unsigned maxPixels=24u*1024*1024;
        if(!character && superProgram && w<=extent/4 && h<=extent/4 &&
           highPixels+16*cost<=maxPixels && upscale4(w,h)){
            highPixels+=16*cost;
            dimensions[id]=unsigned(4*w*2048+4*h);
            restoredSkin[id]=false;
            ++processed;
            ++highCount;
            if(!(highCount&(highCount-1)))rse::mode("Scale4GL",highCount,4*w,S_OK);
            return cost*4;
        }
        if(!upscale(w,h,character,late))return 0;
#ifdef RSE_DETAIL_ATLAS
        // Вторая реконструкция только для компактных непрозрачных атласов.
        // Лимит относится ко всему GL-контексту, включая смену карты.
        constexpr unsigned extraPixels=8u*1024*1024;
        if(character && w<=extent/4 && h<=extent/4 && extraUsed+12*cost<=extraPixels){
            if(upscale(2*w,2*h,true,false,true)){
                extraUsed+=12*cost;
                w*=2;
                h*=2;
                cost*=5;
                ++fineSkins;
            }
        }
#endif
        dimensions[id]=unsigned(2*w*2048+2*h);
        restoredSkin[id]=character;
        if(character)++skins;else ++processed;
        return cost;
    }
};
thread_local Cache cache;
}
void restart(){
    cache.cursor=1;cache.processed=cache.skins=0;characters={};
#ifdef RSE_ATLAS_RGB
    cache.colors=0;
    std::fill_n(cache.fullColor,limit,uintptr_t{});
#endif
}
#ifdef RSE_ATLAS_RGB
unsigned colorCount(){return cache.colors;}
bool registerRGB(unsigned id,unsigned w,unsigned h,const unsigned char* rgb){
    if(!id || id>=limit || w<32 || h<32 || w>512 || h>512 || !rgb)return false;
    const auto token=reinterpret_cast<uintptr_t>(rgb);
    if(cache.fullColor[id]==token && cache.dimensions[id]==w*2048+h)return true;
    if(!cache.owner || cache.owner!=wglGetCurrentContext() || !cache.program)return false;
    if(!uploadAtlas(id,w,h,rgb,cache.generate))return false;
    cache.fullColor[id]=token;
    cache.dimensions[id]=w*2048+h;
    cache.restoredSkin[id]=true;
    ++cache.colors;
    return true;
}
#endif
#ifdef RSE_DETAIL_ATLAS
unsigned fineCharacterCount(){return cache.fineSkins;}
#endif
unsigned characterCount(){return cache.skins;}
void registerCharacter(unsigned id,unsigned w,unsigned h){
    if(id==0 || id>=limit || w<16 || h<16 || w>extent/2 || h>extent/2)return;
    unsigned signature=w*2048+h;
    if(characters.size[id]==signature)return;
    characters.size[id]=signature;
    if(!characters.pending[id]){
        characters.ids[characters.count++]=id;
        characters.pending[id]=true;
    }
}
unsigned networkSize(){return cache.neural?unsigned(cache.wide?network::wideWeights.size():network::weights.size()):0;}
unsigned neuralCount(){return cache.neural?cache.processed:0;}
void process(){
    if(!enhance::upscaleEnabled())return;
    auto& c=cache;
    auto ctx=wglGetCurrentContext();
    if(!ctx)return;
    if(ctx!=c.owner){
        c={};
        c.owner=ctx;
        if(!c.init()){release();c.owner=ctx;return;}
    }
    if(!c.program || (c.cursor>=limit && !characters.count))return;
    auto& gl=c.gl;
    State state(gl);
    gl.bind(framebuffer,c.fbo);
    if(c.table){
        gl.active(unit0+2);
        glBindTexture(GL_TEXTURE_2D,c.table);
    }
    gl.active(unit0);
    gl.use(c.program);
    gl.integer(gl.location(c.program,"sourceMap"),0);
    gl.integer(gl.location(c.program,"cleanFabric"),enhance::texturesOnly);
    gl.integer(gl.location(c.program,"texturesOnly"),enhance::texturesOnly);
    for(auto flag:{GL_BLEND,GL_DEPTH_TEST,GL_ALPHA_TEST,GL_STENCIL_TEST,GL_CULL_FACE,
                   GL_SCISSOR_TEST,GL_COLOR_LOGIC_OP,GL_POLYGON_STIPPLE,GL_FOG})glDisable(flag);
    glColorMask(1,1,1,1);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    unsigned pixels=0;
    while(characters.count && pixels<pixelBudget){
        auto id=characters.ids[--characters.count];
        characters.pending[id]=false;
        pixels+=c.update(id,true);
    }
    const unsigned end=std::min(c.cursor+192,limit);
    while(c.cursor<end && pixels<pixelBudget)pixels+=c.update(c.cursor++);
}
void release(){
    if(cache.owner && cache.owner==wglGetCurrentContext()) {
        if(cache.fbo)cache.gl.remove(1,&cache.fbo);
        if(cache.scaleTable)glDeleteTextures(1,&cache.scaleTable);
        if(cache.table)glDeleteTextures(1,&cache.table);
        if(cache.scratch)glDeleteTextures(1,&cache.scratch);
        if(cache.predictions)glDeleteTextures(1,&cache.predictions);
        if(cache.superProgram)cache.gl.discard(cache.superProgram);
        if(cache.program)cache.gl.discard(cache.program);
    }
    cache={};
}
}
