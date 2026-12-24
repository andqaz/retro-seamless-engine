/**
 * Повторяет проекцию MD3 для каждого видимого источника. Восстанавливает
 * исходную интерполированную позу перед очередной деформацией.
 */
static void RseProjection(void)
{
    static vec4_t original[SHADER_MAX_VERTEXES];
    vec3_t saved,center;
    trRefEntity_t *ent=backEnd.currentEntity;
    if(ent->e.renderfx & RF_THIRD_PERSON)return;
    VectorCopy(ent->e.origin,center);
    center[2]=ent->e.shadowPlane+28;
    RseBegin(center,28);
    for(int j=0;j<backEnd.refdef.num_dlights;j++){
        dlight_t *l=&backEnd.refdef.dlights[j];
        RseDynamic(l->origin,l->radius,l->color);
    }
    const RseRay *rays;
    int count=RseRays(&rays);
    if(!count || glConfig.stencilBits<8){tess.currentStageIteratorFunc();return;}
    VectorCopy(ent->lightDir,saved);
    memcpy(original,tess.xyz,tess.numVertexes*sizeof(vec4_t));
    qglEnable(GL_STENCIL_TEST);
    qglStencilMask(252);
    qglClearStencil(0);
    qglStencilFunc(GL_GREATER,4,252);
    qglStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
    for(int j=0;j<count;j++){
        vec3_t d={rays[j].x,rays[j].y,1};
        for(int k=0;k<3;k++)ent->lightDir[k]=DotProduct(backEnd.or.axis[k],d);
        memcpy(tess.xyz,original,tess.numVertexes*sizeof(vec4_t));
        if(j%63==0)qglClear(GL_STENCIL_BUFFER_BIT);
        qglStencilFunc(GL_GREATER,4*(1+j%63),252);
        rseOpacity=(int)(255*rays[j].alpha+.5f);
        tess.currentStageIteratorFunc();
    }
    rseOpacity=-1;
    VectorCopy(saved,ent->lightDir);
    qglStencilMask(~0u);
    qglDisable(GL_STENCIL_TEST);
}
