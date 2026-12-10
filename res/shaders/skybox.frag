in vec3 viewDirection;

out vec4 FragColor;

void main(){
    FragColor = vec4(toneMap(environmentColor(normalize(viewDirection))), 1.0);
}