/**
 * Использует интерполированные вершины MD2 и точку пола от Yamagi.
 * Поворот от мировой системы к локальной выполняется один раз на лампу.
 */
static void RseAliasPose(gl3_shadowinfo_t *si)
{
    entity_t *e=si->entity;
    RseBegin(e->origin,e->origin[2]-si->lightspot[2]);
    if(r_newrefdef.lightstyles)for(int j=0;j<MAX_LIGHTSTYLES;j++)
        RseStyle(j,r_newrefdef.lightstyles[j].rgb[0]);
    for(int j=0;j<r_newrefdef.num_dlights;j++){
        dlight_t *light=&r_newrefdef.dlights[j];
        RseDynamic(light->origin,light->intensity,light->color);
    }
    const RseRay *rays;
    int count=RseRays(&rays);
    if(!count){DrawAliasShadow(si);return;}
    float yaw=e->angles[1]*.01745329252f,c=cosf(yaw),s=sinf(yaw);
    // Одна загрузка MD2 на все лампы. Проекцию выполняет матрица на GPU.
    si->rseProject=1;
    DrawAliasShadow(si);
    hmm_mat4 base=gl3state.uni3DData.transModelMat4;
    float h=e->origin[2]-si->lightspot[2];
    glBlendFunc(GL_ZERO,GL_ONE_MINUS_CONSTANT_ALPHA);
    glStencilMask(252);
    glClearStencil(0);
    glStencilFunc(GL_GREATER,4,252);
    glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
    for(int j=0;j<count;j++){
        if(j%63==0)glClear(GL_STENCIL_BUFFER_BIT);
        glStencilFunc(GL_GREATER,4*(1+j%63),252);
        hmm_mat4 matrix=HMM_Mat4d(1);
        matrix.Elements[2][0]=-rays[j].x*c-rays[j].y*s;
        matrix.Elements[2][1]=-rays[j].y*c+rays[j].x*s;
        matrix.Elements[2][2]=0;
        matrix.Elements[3][0]=h*matrix.Elements[2][0];
        matrix.Elements[3][1]=h*matrix.Elements[2][1];
        matrix.Elements[3][2]=.1f-h;
        gl3state.uni3DData.transModelMat4=HMM_MultiplyMat4(base,matrix);
        GL3_UpdateUBO3D();
        glBlendColor(0,0,0,rays[j].alpha);
        glDrawElements(GL_TRIANGLES,da_count(idxBuf),GL_UNSIGNED_SHORT,NULL);
        ++gl3_num3Ddraws;
    }
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glBlendColor(0,0,0,0);
    gl3state.uni3DData.transModelMat4=base;
    GL3_UpdateUBO3D();
    glStencilMask(~0u);
    glClearStencil(1);
    glStencilFunc(GL_EQUAL,1,2);
    glStencilOp(GL_KEEP,GL_KEEP,GL_INCR);
}
