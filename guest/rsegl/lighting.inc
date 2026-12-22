/* Методы освещения, материала и генерации координат OpenGL 1.1.
 * Используется в DLL и VMM после старого диапазона номеров протокола.
 * Векторные вызовы читают только компоненты, определённые именем параметра. */
RGL(ColorMaterial, (GLenum face, GLenum mode), (face, mode))
RGL(Lightf, (GLenum light, GLenum key, GLfloat v), (light, key, v))
RGL(Lighti, (GLenum light, GLenum key, GLint v), (light, key, v))
RGL(Lightfv, (GLenum light, GLenum key, const GLfloat *v), (light, key, v[0], lightWidth(key)>1?v[1]:0.f, lightWidth(key)>2?v[2]:0.f, lightWidth(key)>3?v[3]:0.f))
RGL(LightModelf, (GLenum key, GLfloat v), (key, v))
RGL(LightModeli, (GLenum key, GLint v), (key, v))
RGL(LightModelfv, (GLenum key, const GLfloat *v), (key, v[0], key==GL_LIGHT_MODEL_AMBIENT?v[1]:0.f, key==GL_LIGHT_MODEL_AMBIENT?v[2]:0.f, key==GL_LIGHT_MODEL_AMBIENT?v[3]:0.f))
RGL(Materialf, (GLenum face, GLenum key, GLfloat v), (face, key, v))
RGL(Materiali, (GLenum face, GLenum key, GLint v), (face, key, v))
RGL(Materialfv, (GLenum face, GLenum key, const GLfloat *v), (face, key, v[0], materialWidth(key)>1?v[1]:0.f, materialWidth(key)>2?v[2]:0.f, materialWidth(key)>3?v[3]:0.f))
RGL(TexGeni, (GLenum coord, GLenum key, GLint value), (coord, key, value))
RGL(TexGenf, (GLenum coord, GLenum key, GLfloat value), (coord, key, value))
RGL(TexGenfv, (GLenum coord, GLenum key, const GLfloat *v), (coord, key, v[0], key==GL_TEXTURE_GEN_MODE?0.f:v[1], key==GL_TEXTURE_GEN_MODE?0.f:v[2], key==GL_TEXTURE_GEN_MODE?0.f:v[3]))
