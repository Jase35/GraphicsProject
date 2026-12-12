#version 430 core
#extension GL_ARB_bindless_texture : require

#define MATERIAL_DIFFUSE    0
#define MATERIAL_SPECULAR   1
#define MATERIAL_DIELECTRIC 2
#define MATERIAL_EMISSIVE   3

const int MAX_REFLECTIONS = 8;
const int SAMPLES_PER_PIXEL = 256;
const int MAX_TRAVERSAL_STACK = 32;
const float FLOAT_MAX = 1000000000.0;
const float PI = 3.14159265;
const float EPSILON = 0.00001;
const float SURFACE_OFFSET = 0.0001;
const vec3 ENVIRONMENT_COLOR = vec3(0.0);

layout (std140, binding = 0) uniform ResolutionBuffer{
    ivec2 windowResolution;
    uint instanceCount;
    uint sphereCount;
    uint frameIndex;
};

layout (std140, binding = 1) uniform CameraBuffer{
    mat4 view;
    mat4 projection;
    vec4 position;
}camera;

struct GPUVertex{
    vec4 position; // W is uv.x.
    vec4 normal; // W is uv.y.
};

struct GPUSphere{
    vec3 position;
    float diameter;
    uint materialIndex;
    mat4 rotation;
};

struct GPUMaterial{
    vec4 baseColor;
    int type;
    float emission;
    sampler2D colorTexture;
    float roughness;
    float refractive;
};

struct InstanceData{
    mat4 modelMatrix;
    mat4 inverseModelMatrix;
    vec4 normalMatrix[3];
    uvec4 geometry;
    vec4 boundMin;
    vec4 boundMax;
    uvec4 material; // X is the material index.
};

struct BVHNode{
    vec3 boundMin;
    uint leftVsStart;
    vec3 boundMax;
    uint count; // 0 means inner node.
};

struct CubeMap{
    sampler2D xPos;
    sampler2D xNeg;
    sampler2D yPos;
    sampler2D yNeg;
    sampler2D zPos;
    sampler2D zNeg;
};

layout (std430, binding = 0) readonly buffer InstanceBuffer{
    InstanceData instances[];
};

layout (std430, binding = 3) readonly buffer VertexBuffer{
    GPUVertex vertices[];
};

layout (std430, binding = 4) readonly buffer IndexBuffer{
    uint indices[];
};

layout (std430, binding = 5) readonly buffer SphereBuffer{
    GPUSphere spheres[];
};

layout (std430, binding = 6) readonly buffer BVHNodeBuffer{
    BVHNode bvhNodes[];
};

layout (std430, binding = 7) readonly buffer MaterialBuffer{
    GPUMaterial materials[];
};

layout (std430, binding = 8) readonly buffer CubeMapBuffer{
    CubeMap cubeMaps[];
};

/*layout (std430, binding = 6) readonly buffer InstanceBuffer{
    GPUInstace instances[];
};*/

// Random helper stuff.
uint hash(uint value){
    uint state = value * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float randFloat(inout uint seed){
    seed = hash(seed);
    return float(seed) / 4294967296.0;
}

vec4 materialColor(uint materialIndex, vec2 uv, vec2 uvDx, vec2 uvDy){
    vec4 color = materials[materialIndex].baseColor;
    if(uvec2(materials[materialIndex].colorTexture) != uvec2(0u)){
        color *= textureGrad(materials[materialIndex].colorTexture, uv, uvDx, uvDy);
    }
    return color;
}

vec2 sphereUV(vec3 normal){
    return vec2(
        0.5 + atan(normal.z, normal.x) / (2.0 * PI),
        0.5 - asin(clamp(normal.y, -1.0, 1.0)) / PI
    );
}

// Ray-box intersection.
bool hitBox(vec3 boundMin, vec3 boundMax, vec3 rayOrigin, vec3 inverseDirection, float maxT){
    vec3 t0 = (boundMin - rayOrigin) * inverseDirection;
    vec3 t1 = (boundMax - rayOrigin) * inverseDirection;

    vec3 tSmall = min(t0, t1);
    vec3 tBig = max(t0, t1);

    float tMin = max(max(tSmall.x, tSmall.y), tSmall.z);
    float tMax = min(min(tBig.x, tBig.y), tBig.z);

    float tEnter = max(tMin, 0.0);
    return tMax >= tEnter && tEnter <= maxT;
}

vec3 randomUnitVector(inout uint seed){
    float z = (randFloat(seed) * 2.0) - 1.0;
    float angle = randFloat(seed) * 2.0 * PI;
    float radius = sqrt(max(0.0, 1.0 - (z * z)));
    return vec3(radius * cos(angle), radius * sin(angle), z);
}

vec3 randomCosineDirection(inout uint seed){
    float r1 = randFloat(seed);
    float r2 = randFloat(seed);

    float phi = 2.0 * PI * r1;
    float x = cos(phi) * sqrt(r2);
    float y = sin(phi) * sqrt(r2);
    float z = sqrt(1.0 - r2);

    return vec3(x, y, z);
}

vec3 randomToSphere(float radius, float distSquared, inout uint seed){
    float r1 = randFloat(seed);
    float r2 = randFloat(seed);
    float z = 1.0 + r2 * (sqrt(1.0 - (radius * radius) / distSquared) - 1.0);

    float phi = 2.0 * PI * r1;
    float x = cos(phi) * sqrt(1.0 - z * z);
    float y = sin(phi) * sqrt(1.0 - z * z);

    return vec3(x, y, z);
}

// Orthonormal basis.
struct ONB{
    vec3 u;
    vec3 v;
    vec3 w;
};

ONB buildONB(vec3 n){
    ONB uvw;
    uvw.w = normalize(n);
    vec3 a = (abs(uvw.w.x) > 0.9) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    uvw.v = normalize(cross(uvw.w, a));
    uvw.u = cross(uvw.w, uvw.v);
    return uvw;
}

vec3 localONB(ONB uvw, vec3 a){
    return (a.x * uvw.u) + (a.y * uvw.v) + (a.z * uvw.w);
}

float cosinePdf(vec3 normal, vec3 direction){
    float cosine = dot(direction, normal);
    if(cosine <= 0.0){
        return 0.0;
    }
    return cosine / PI;
}

vec3 sampleCosine(vec3 normal, inout uint seed){
    ONB uvw = buildONB(normal);
    return localONB(uvw, randomCosineDirection(seed));
}

float spherePdf(GPUSphere sphere, vec3 origin, vec3 direction){
    float radius = sphere.diameter * 0.5;
    vec3 toCenter = sphere.position - origin;
    float distSquared = dot(toCenter, toCenter);
    if(distSquared <= radius * radius){
        return 0.0;
    }

    float tc = dot(toCenter, direction);
    float d2 = distSquared - tc * tc;
    if(d2 > radius * radius){
        return 0.0;
    }
    float thc = sqrt(radius * radius - d2);
    float t = tc - thc;
    if(t < EPSILON){
        t = tc + thc;
        if(t < EPSILON){
            return 0.0;
        }
    }

    float cosThetaMax = sqrt(1.0 - (radius * radius) / distSquared);
    float solidAngle = 2.0 * PI * (1.0 - cosThetaMax);
    return 1.0 / solidAngle;
}

vec3 sampleSphere(GPUSphere sphere, vec3 origin, inout uint seed){
    vec3 direction = sphere.position - origin;
    float distSquared = dot(direction, direction);
    float radius = sphere.diameter * 0.5;
    if(distSquared <= radius * radius){
        return randomUnitVector(seed);
    }
    ONB uvw = buildONB(direction);
    return localONB(uvw, randomToSphere(radius, distSquared, seed));
}

float reflectance(float cosine, float refractionIndex){
    // Schlick's approximation.
    float r0 = (1.0 - refractionIndex) / (1.0 + refractionIndex);
    r0 = r0 * r0;
    return r0 + (1.0 - r0) * pow(1.0 - cosine, 5.0);
}

bool traceScene(vec3 rayOrigin, vec3 rayDirection, out vec3 hitPosition, out vec3 hitNormal, out vec3 hitColor, out uint hitMaterial){
    hitPosition = vec3(0.0);
    hitNormal = vec3(0.0);
    hitColor = vec3(0.0);
    hitMaterial = 0u;

    float tMin = -1.0;
    int sphereIndex = -1;
    int instanceIndex = -1;
    vec3 triangleNormal = vec3(0.0);
    vec2 triangleUV = vec2(0.0);

    vec3 inverseDirection = 1.0 / rayDirection;

    // Check mesh instances and their BVHs.
    for(uint i = 0u; i < instanceCount; i++){
        InstanceData instance = instances[i];
        uint vertexOffset = instance.geometry.x;
        uint triangleOffset = instance.geometry.y;
        uint triangleCount = instance.geometry.z;
        uint nodeOffset = instance.geometry.w;

        if(triangleCount == 0u){
            continue;
        }

        if(!hitBox(vec3(instance.boundMin), vec3(instance.boundMax), rayOrigin, inverseDirection, tMin < 0.0 ? FLOAT_MAX : tMin)){
            continue;
        }

        vec3 localOrigin = vec3(instance.inverseModelMatrix * vec4(rayOrigin, 1.0));
        vec3 localDirection = vec3(instance.inverseModelMatrix * vec4(rayDirection, 0.0));
        vec3 localInverseDirection = 1.0 / localDirection;

        uint stack[MAX_TRAVERSAL_STACK];
        int stackPointer = 0;
        stack[stackPointer++] = 0u; // Root.

        while(stackPointer > 0){
            BVHNode node = bvhNodes[nodeOffset + stack[--stackPointer]];

            if(!hitBox(node.boundMin, node.boundMax, localOrigin, localInverseDirection, tMin < 0.0 ? FLOAT_MAX : tMin)){
                continue;
            }

            if(node.count > 0u){
                uint start = triangleOffset + node.leftVsStart * 3u;
                uint end = start + node.count * 3u;

                for(uint index = start; index < end; index += 3u){
                    vec3 p0 = vec3(vertices[vertexOffset + indices[index]].position);
                    vec3 p1 = vec3(vertices[vertexOffset + indices[index + 1u]].position);
                    vec3 p2 = vec3(vertices[vertexOffset + indices[index + 2u]].position);

                    vec3 edge1 = p1 - p0;
                    vec3 edge2 = p2 - p0;

                    vec3 pVec = cross(localDirection, edge2);
                    float determinant = dot(edge1, pVec);
                    if(abs(determinant) < EPSILON){
                        continue;
                    }

                    float inverseDeterminant = 1.0 / determinant;
                    vec3 tVec = localOrigin - p0;
                    float u = dot(tVec, pVec) * inverseDeterminant;
                    if(u < 0.0 || u > 1.0){
                        continue;
                    }

                    vec3 qVec = cross(tVec, edge1);
                    float v = dot(localDirection, qVec) * inverseDeterminant;
                    if(v < 0.0 || u + v > 1.0){
                        continue;
                    }

                    float t = dot(edge2, qVec) * inverseDeterminant;
                    if(t < EPSILON){
                        continue;
                    }

                    if(t < tMin || tMin < 0.0){
                        tMin = t;
                        instanceIndex = int(i);

                        float w = 1.0 - u - v;
                        vec3 n0 = vertices[vertexOffset + indices[index]].normal.xyz;
                        vec3 n1 = vertices[vertexOffset + indices[index + 1u]].normal.xyz;
                        vec3 n2 = vertices[vertexOffset + indices[index + 2u]].normal.xyz;
                        vec3 localNormal = (n0 * w) + (n1 * u) + (n2 * v);
                        if(length(localNormal) < 0.0001){
                            localNormal = cross(edge1, edge2);
                        }

                        mat3 normalMatrix = mat3(
                            instance.normalMatrix[0].xyz,
                            instance.normalMatrix[1].xyz,
                            instance.normalMatrix[2].xyz
                        );
                        triangleNormal = normalize(normalMatrix * localNormal);

                        vec2 uv0 = vec2(vertices[vertexOffset + indices[index]].position.w, vertices[vertexOffset + indices[index]].normal.w);
                        vec2 uv1 = vec2(vertices[vertexOffset + indices[index + 1u]].position.w, vertices[vertexOffset + indices[index + 1u]].normal.w);
                        vec2 uv2 = vec2(vertices[vertexOffset + indices[index + 2u]].position.w, vertices[vertexOffset + indices[index + 2u]].normal.w);
                        triangleUV = (uv0 * w) + (uv1 * u) + (uv2 * v);
                    }
                }
            }else{
                stack[stackPointer++] = node.leftVsStart + 1u;
                stack[stackPointer++] = node.leftVsStart;
            }
        }
    }

    // Check spheres.
    for(int i = 0; i < sphereCount; i++){
        GPUSphere sphere = spheres[i];
        float radius = sphere.diameter * 0.5;
        vec3 toCenter = sphere.position - rayOrigin;
        float tc = dot(toCenter, rayDirection);
        float distSquared = dot(toCenter, toCenter) - tc * tc;
        if(distSquared > radius * radius){
            continue;
        }
        float thc = sqrt(radius * radius - distSquared);
        float t = tc - thc;
        if(t < EPSILON){
            // Inside the sphere.
            t = tc + thc;
            if(t < EPSILON){
                continue;
            }
        }

        if(t < tMin || tMin < 0.0){
            tMin = t;
            sphereIndex = i;
            instanceIndex = -1; // Sphere is closer than triangle.
        }
    }

    hitPosition = rayOrigin + rayDirection * tMin;
    if(instanceIndex >= 0){
        hitNormal = triangleNormal;
        hitMaterial = instances[instanceIndex].material.x;
        hitColor = materialColor(hitMaterial, triangleUV, vec2(0.0), vec2(0.0)).rgb;
        return true;
    }else if(sphereIndex >= 0){
        GPUSphere sphere = spheres[sphereIndex];
        hitNormal = normalize(hitPosition - sphere.position);
        hitMaterial = sphere.materialIndex;
        hitColor = materialColor(hitMaterial, sphereUV(transpose(mat3(sphere.rotation)) * hitNormal), vec2(0.0), vec2(0.0)).rgb;
        return true;
    }

    return false;
}

vec3 environmentColor(vec3 direction){
    if(cubeMaps.length() == 0){
        return ENVIRONMENT_COLOR;
    }

    CubeMap cm = cubeMaps[0];

    vec3 a = abs(direction);
    sampler2D side;
    vec2 uv;
    if(a.x >= a.y && a.x >= a.z){
        // X
        side = (direction.x >= 0.0) ? cm.xPos : cm.xNeg;
        uv = (
            (direction.x >= 0.0) ? 
            vec2(-direction.z, -direction.y) : 
            vec2(direction.z, -direction.y)
        ) / a.x;
    }else if(a.y >= a.z){
        // Y
        side = (direction.y >= 0.0) ? cm.yPos : cm.yNeg;
        uv = (
            (direction.y >= 0.0) ? 
            vec2(direction.x, direction.z) : 
            vec2(direction.x, -direction.z)
        ) / a.y;
    }else{
        // Z
        side = (direction.z >= 0.0) ? cm.zPos : cm.zNeg;
        uv = (
            (direction.z >= 0.0) ? 
            vec2(direction.x, -direction.y) : 
            vec2(-direction.x, -direction.y)
        ) / a.z;
    }
    uv = uv * 0.5 + 0.5;

    return textureLod(side, uv, 0.0).rgb;
}

int countLights(){
    int count = 0;
    for(int i = 0; i < sphereCount; i++){
        if(materials[spheres[i].materialIndex].type == MATERIAL_EMISSIVE){
            count++;
        }
    }
    return count;
}

float lightsPdf(vec3 origin, vec3 direction, int lightCount){
    float weight = 1.0 / float(lightCount);
    float sum = 0.0;

    for(int i = 0; i < sphereCount; i++){
        if(materials[spheres[i].materialIndex].type == MATERIAL_EMISSIVE){
            sum += weight * spherePdf(spheres[i], origin, direction);
        }
    }

    return sum;
}

vec3 sampleLights(vec3 origin, int lightCount, inout uint seed){
    int target = int(randFloat(seed) * float(lightCount));
    if(target >= lightCount){
        target = lightCount - 1;
    }

    int index = 0;
    for(int i = 0; i < sphereCount; i++){
        if(materials[spheres[i].materialIndex].type == MATERIAL_EMISSIVE){
            if(index == target){
                return sampleSphere(spheres[i], origin, seed);
            }
            index++;
        }
    }

    return vec3(0.0, 1.0, 0.0);
}

vec3 tracePath(inout uint seed, int lightCount, uint startMaterial, vec4 startColor, vec3 startPosition, vec3 startNormal){
    vec3 position = startPosition;
    vec3 normal = normalize(startNormal);
    vec3 color = startColor.rgb;
    uint materialIndex = startMaterial;
    vec3 inDirection = normalize(startPosition - camera.position.xyz);

    vec3 radiance = vec3(0.0);
    vec3 throughput = vec3(1.0);

    for(int bounce = 0; bounce < MAX_REFLECTIONS; bounce++){
        int materialType = materials[materialIndex].type;

        if(materialType == MATERIAL_EMISSIVE){
            radiance += throughput * color * materials[materialIndex].emission;
            break;
        }

        bool frontFace = dot(normal, inDirection) <= 0.0;
        if(!frontFace){
            normal = -normal;
        }

        vec3 outDirection;
        vec3 offsetNormal = normal;
        vec3 weight = color;

        if(materialType == MATERIAL_DIELECTRIC){
            float refractiveIndex = materials[materialIndex].refractive;
            float eta = frontFace ? (1.0 / refractiveIndex) : refractiveIndex;
            float cosTheta = min(dot(-inDirection, normal), 1.0);
            float sinTheta = sqrt(max(0.0, 1.0 - (cosTheta * cosTheta)));

            if((eta * sinTheta) > 1.0 || randFloat(seed) < reflectance(cosTheta, eta)){
                outDirection = reflect(inDirection, normal);
            }else{
                outDirection = refract(inDirection, normal, eta);
                offsetNormal = -normal; // Offset to the other side.
            }
            outDirection = normalize(outDirection);
        }else if(materialType == MATERIAL_SPECULAR){
            vec3 reflected = reflect(inDirection, normal);
            vec3 scattered = reflected + (materials[materialIndex].roughness * randomUnitVector(seed));
            if(dot(scattered, normal) <= 0.0){
                break;
            }
            outDirection = normalize(scattered);
        }else if(materialType == MATERIAL_DIFFUSE){
            vec3 scatterOrigin = position + (normal * SURFACE_OFFSET);
            if(lightCount > 0){
                if(randFloat(seed) < 0.5){
                    outDirection = sampleLights(scatterOrigin, lightCount, seed);
                }else{
                    outDirection = sampleCosine(normal, seed);
                }
                outDirection = normalize(outDirection);

                float cosTheta = dot(normal, outDirection);
                if(cosTheta <= 0.0){
                    break;
                }

                float scatteringPdf = cosTheta / PI;
                float pdfValue = (0.5 * lightsPdf(scatterOrigin, outDirection, lightCount)) + (0.5 * cosinePdf(normal, outDirection));
                if(pdfValue <= 0.0){
                    break;
                }

                weight = color * (scatteringPdf / pdfValue);
            }else{
                outDirection = normalize(sampleCosine(normal, seed));
                if(dot(normal, outDirection) <= 0.0){
                    break;
                }
            }
        }else{
            outDirection = normalize(reflect(inDirection, normal));
        }

        throughput *= weight;

        if(!traceScene(position + (offsetNormal * SURFACE_OFFSET), outDirection, position, normal, color, materialIndex)){
            radiance += throughput * environmentColor(outDirection);
            break;
        }

        inDirection = outDirection;
    }

    return radiance;
}

vec3 toneMap(vec3 color){
    return clamp((color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
}

vec4 castRay(vec2 coord, uint startMaterial, vec4 startColor, vec3 startPosition, vec3 startNormal){
    uint seed = hash(floatBitsToUint(coord.x) ^ hash(floatBitsToUint(coord.y) ^ hash(frameIndex)));
    int lightCount = countLights();

    vec3 radiance = vec3(0.0);
    for(int i = 0; i < SAMPLES_PER_PIXEL; i++){
        radiance += tracePath(seed, lightCount, startMaterial, startColor, startPosition, startNormal);
    }

    return vec4(toneMap(radiance / float(SAMPLES_PER_PIXEL)), startColor.a);
}