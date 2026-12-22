/**
 * Общая система координат для создания и чтения карты направленного света.
 * Расстояния нормированы ближней плоскостью, оси света закреплены в мире.
 */
R"MAP(
uniform vec2 lightSlope;
vec3 lightBasis(vec3 point) {
    vec3 axis=normalize(vec3(lightSlope,1.0));
    vec3 right=normalize(vec3(1.0,0.0,-lightSlope.x));
    vec3 up=cross(axis,right);
    return vec3(dot(point,right),dot(point,up),-dot(point,axis));
}
// Привязка к целым текселям уровня удерживает края на месте при движении.
vec3 lightWorld(vec3 world) {
    vec3 origin=lightBasis(gl_ModelViewMatrixInverse[3].xyz);
    float nearZ=abs(gl_ProjectionMatrix[3].z/(gl_ProjectionMatrix[2].z-1.0));
    vec3 span=nearZ*vec3(72.0,72.0,96.0);
    vec2 snapped=floor(origin.xy*768.0/span.xy+.5);
    return lightBasis(world)/span-vec3(snapped/768.0,origin.z/span.z)+.5;
}
vec3 lightPosition(vec2 uv,float z) {
    vec4 view=gl_ProjectionMatrixInverse*vec4(uv*2.0-1.0,z*2.0-1.0,1.0);
    return lightWorld((gl_ModelViewMatrixInverse*view).xyz/max(view.w,.000001));
}
)MAP"