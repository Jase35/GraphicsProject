out vec3 viewDirection;

void main(){
    vec2 pos = vec2(
        (gl_VertexID == 1) ? 3.0 : -1.0,
        (gl_VertexID == 2) ? 3.0 : -1.0
    );

    vec3 viewSpace = vec3(pos.x / camera.projection[0][0], pos.y / camera.projection[1][1], -1.0);
    viewDirection = transpose(mat3(camera.view)) * viewSpace;
    
    gl_Position = vec4(pos, 1.0, 1.0);
}
