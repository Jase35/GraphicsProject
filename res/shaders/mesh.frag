sample in vec3 fragPosition;
sample in vec3 fragNormal;
sample in vec2 fragTextureUV;
flat in uint fragInstance;

out vec4 FragColor;

void main(){
    uint materialIndex = instances[fragInstance].material.x;
    vec4 color = materialColor(
        materialIndex,
        fragTextureUV,
        dFdx(fragTextureUV),
        dFdy(fragTextureUV)
    );

    FragColor = castRay(gl_FragCoord.xy, materialIndex, color, fragPosition, fragNormal);
}