layout (location = 0) uniform uint instanceOffset;

sample out vec3 fragViewPosition;
flat out uint sphereIndex;

void main(){
    sphereIndex = instanceOffset + uint(gl_InstanceID);
    GPUSphere sphere = spheres[sphereIndex];
    float radius = 0.5 * sphere.diameter;

    vec2 corner = vec2(
        (gl_VertexID & 1) == 0 ? -1.0 : 1.0,
        (gl_VertexID & 2) == 0 ? -1.0 : 1.0
    );

    vec3 viewCenter = (camera.view * vec4(sphere.position, 1.0)).xyz;
    float centerDistance = length(viewCenter);
    vec3 axis = viewCenter / centerDistance;
    vec3 up = abs(axis.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 right = normalize(cross(axis, up));
    up = cross(right, axis);

    float halfSize = radius * centerDistance * inversesqrt(max((centerDistance * centerDistance) - (radius * radius), 1e-6));
    vec3 viewPosition = viewCenter + (((right * corner.x) + (up * corner.y)) * halfSize);

    fragViewPosition = viewPosition;
    gl_Position = camera.projection * vec4(viewPosition, 1.0);
}