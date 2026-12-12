in vec3 fragViewPosition;
flat in uint sphereIndex;

out vec4 FragColor;

void main(){
    GPUSphere sphere = spheres[sphereIndex];
    float radius = 0.5 * sphere.diameter;

    vec3 rayDirection = normalize(transpose(mat3(camera.view)) * fragViewPosition);
    vec3 toCenter = sphere.position - camera.position.xyz;
    float tc = dot(toCenter, rayDirection);
    float distanceSquared = dot(toCenter, toCenter) - (tc * tc);
    if(tc < 0.0 || distanceSquared > (radius * radius)){
        discard;
    }

    float t = tc - sqrt((radius * radius) - distanceSquared);
    vec3 worldPosition = camera.position.xyz + (rayDirection * t);
    vec3 worldNormal = (worldPosition - sphere.position) / radius;

    vec2 uv = sphereUV(transpose(mat3(sphere.rotation)) * worldNormal);
    vec4 color = materialColor(sphere.materialIndex, uv, dFdx(uv), dFdy(uv));

    FragColor = castRay(gl_FragCoord.xy, sphere.materialIndex, color, worldPosition, worldNormal);
}