layout (location = 0) uniform uint instanceOffset;

sample out vec3 fragViewPosition;
flat out uint sphereIndex;

const vec2 CORNERS[4] = vec2[](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2(-1.0,  1.0),
    vec2( 1.0,  1.0)
);

void main(){
    sphereIndex = instanceOffset + uint(gl_InstanceID);
    GPUSphere sphere = spheres[sphereIndex];
    float radius = sphere.diameter * 0.5;

    vec2 corner = CORNERS[gl_VertexID];
    vec3 viewCenter = (camera.view * vec4(sphere.position, 1.0)).xyz;
    vec3 viewPosition = viewCenter + vec3(corner * radius * 1.5, 0.0);

    fragViewPosition = viewPosition;
    gl_Position = camera.projection * vec4(viewPosition, 1.0);
}