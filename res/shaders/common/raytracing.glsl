#version 430 core
#extension GL_ARB_bindless_texture : require

#define MATERIAL_DIFFUSE    0
#define MATERIAL_SPECULAR   1
#define MATERIAL_DIALECTRIC 2
#define MATERIAL_EMISSIVE   3

const int MAX_REFLECTIONS = 50;
const int SAMPLES_PER_PIXEL = 64;
const int MAX_TRAVERSAL_STACK = 32;
const float FLOAT_MAX = 3.402823466e+38;
const float PI = 3.14159265358979323846;
const float SURFACE_OFFSET = 0.0001;
const vec3 ENVIRONMENT_COLOR = vec3(0.0);
const float EXPOSURE = 1.0;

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
    vec4 position; // w = uv.x
    vec4 normal; // w = uv.y
};

struct GPUSphere{
    vec3 position;
    float diameter;
    uint materialIndex;
};

struct GPUMaterial{
    vec4 baseColor;
    int type; // Material types.
    float emissionStrength; // Only used by emmissive materials..
    sampler2D colorTexture; // Bindless handle. 0 when there is no texture.
    float roughness; // Only used by specular materials. 0 = perfect mirror.
    float refractiveIndex; // Only used by dielectric materials.
};

struct InstanceData{
    mat4 modelMatrix;
    mat4 inverseModelMatrix;
    vec4 normalMatrix[3];
    uvec4 geometry;
    vec4 boundMin;
    vec4 boundMax;
    uvec4 material; // x = material index.
};

struct BVHNode{
    vec3 boundMin;
    uint leftOrStart;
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

vec4 materialColor(uint materialIndex, vec2 uv, vec2 uvDx, vec2 uvDy){
    vec4 color = materials[materialIndex].baseColor;
    if(uvec2(materials[materialIndex].colorTexture) != uvec2(0u)){
        color *= textureGrad(materials[materialIndex].colorTexture, uv, uvDx, uvDy);
    }
    return color;
}

vec2 sphereUV(vec3 normal){
    return vec2(
        0.5 + (atan(normal.z, normal.x) / (2.0 * PI)),
        0.5 - (asin(clamp(normal.y, -1.0, 1.0)) / PI)
    );
}

struct Ray{
    vec3 origin;
    vec3 direction;
    vec3 invDirection;
};

Ray createRay(vec3 origin, vec3 direction){
    Ray ray;
    ray.origin = origin;
    ray.direction = direction;
    ray.invDirection = 1.0 / direction;
    return ray;
}

bool intersectsBox(vec3 boundMin, vec3 boundMax, Ray ray, float maxT, out float enterT){
    vec3 tn = (boundMin - ray.origin) * ray.invDirection;
    vec3 tp = (boundMax - ray.origin) * ray.invDirection;

    vec3 ts = min(tn, tp);
    vec3 tb = max(tn, tp);

    float tmin = max(max(ts.x, ts.y), ts.z);
    float tmax = min(min(tb.x, tb.y), tb.z);

    enterT = max(tmin, 0.0);

    return tmax >= enterT && enterT <= maxT;
}

struct CandidateCursor{
    uint stack[MAX_TRAVERSAL_STACK];
    int stackSize;
    uint nextIndex;
    uint leafEnd;
    uint indexOffset;
    uint nodeOffset;
};

CandidateCursor beginCandidates(uint indexOffset, uint nodeOffset){
    CandidateCursor cursor;
    cursor.stack[0] = 0u; // Root.
    cursor.stackSize = 1;
    cursor.nextIndex = 0u;
    cursor.leafEnd = 0u;
    cursor.indexOffset = indexOffset;
    cursor.nodeOffset = nodeOffset;
    return cursor;
}

bool nextCandidate(inout CandidateCursor cursor, Ray ray, float maxT, out uint triangleIndex){
    triangleIndex = 0u;

    while(true){
        if(cursor.nextIndex < cursor.leafEnd){
            triangleIndex = cursor.nextIndex;
            cursor.nextIndex += 3u;

            return true;
        }

        if(cursor.stackSize == 0){
            return false;
        }

        cursor.stackSize--;
        BVHNode node = bvhNodes[cursor.nodeOffset + cursor.stack[cursor.stackSize]];

        float enterT;
        if(!intersectsBox(node.boundMin, node.boundMax, ray, maxT, enterT)){
            continue;
        }

        if(node.count > 0u){
            cursor.nextIndex = cursor.indexOffset + (node.leftOrStart * 3u);
            cursor.leafEnd = cursor.nextIndex + (node.count * 3u);
        }else{
            if(cursor.stackSize + 2 <= MAX_TRAVERSAL_STACK){
                cursor.stack[cursor.stackSize++] = node.leftOrStart + 1u;
                cursor.stack[cursor.stackSize++] = node.leftOrStart;
            }
        }
    }
}

uint hash(uint value){
    uint state = (value * 747796405u) + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float randomFloat(inout uint seed){
    seed = hash(seed);
    return float(seed >> 8u) * (1.0 / 16777216.0);
}

vec3 randomNormal(inout uint seed){
    float z = (randomFloat(seed) * 2.0) - 1.0;
    float angle = randomFloat(seed) * 2.0 * PI;
    float r = sqrt(max(0.0, 1.0 - (z * z)));
    return vec3(r * cos(angle), r * sin(angle), z);
}

vec3 cosineSampleHemisphere(vec3 normal, inout uint seed){
    vec3 direction = normal + randomNormal(seed);
    float lengthSquared = dot(direction, direction);
    return lengthSquared > 1e-8 ? direction * inversesqrt(lengthSquared) : normal;
}

bool traceScene(vec3 origin, vec3 direction, out vec3 hitPosition, out vec3 hitNormal, out vec3 hitColor, out uint hitMaterial){
    const float EPSILON = 0.00001;

    vec3 currentOrigin = origin;
    vec3 currentDirection = direction;

    hitPosition = vec3(0.0);
    hitNormal = vec3(0.0);
    hitColor = vec3(0.0);
    hitMaterial = 0u;

    {
        float minT = -1.0f;
        int sphereIndex = -1;
        int triangleIndex = -1;
        vec3 triangleNormal = vec3(0.0);
        vec2 triangleUV = vec2(0.0);

        Ray worldRay = createRay(currentOrigin, currentDirection);

        for(uint i = 0u; i < instanceCount; i++){
            InstanceData instance = instances[i];
            uint vertexOffset = instance.geometry.x;
            uint triangleOffset = instance.geometry.y;
            uint triangleCount = instance.geometry.z;
            uint nodeOffset = instance.geometry.w;

            if(triangleCount == 0u){
                continue;
            }

            float enterT;
            if(!intersectsBox(vec3(instance.boundMin), vec3(instance.boundMax), worldRay, minT < 0.0 ? FLOAT_MAX : minT, enterT)){
                continue;
            }

            Ray localRay = createRay(
                vec3(instance.inverseModelMatrix * vec4(currentOrigin, 1.0)),
                vec3(instance.inverseModelMatrix * vec4(currentDirection, 0.0))
            );

            CandidateCursor cursor = beginCandidates(triangleOffset, nodeOffset);

            uint can;
            while(nextCandidate(cursor, localRay, minT < 0.0 ? FLOAT_MAX : minT, can)){
                vec3 p0 = vec3(vertices[vertexOffset + indices[can]].position);
                vec3 p1 = vec3(vertices[vertexOffset + indices[can + 1u]].position);
                vec3 p2 = vec3(vertices[vertexOffset + indices[can + 2u]].position);

                vec3 v0v1 = p1 - p0;
                vec3 v0v2 = p2 - p0;

                vec3 pv = cross(localRay.direction, v0v2);
                float det = dot(v0v1, pv);
                if(abs(det) < EPSILON){
                    continue;
                }

                float invDet = 1.0 / det;
                vec3 tv = localRay.origin - p0;
                float u = dot(tv, pv) * invDet;
                if(u < 0.0 || u > 1.0){
                    continue;
                }

                vec3 qv = cross(tv, v0v1);
                float v = dot(localRay.direction, qv) * invDet;
                if(v < 0.0 || (u + v) > 1.0){
                    continue;
                }

                float t = dot(v0v2, qv) * invDet;
                if(t < EPSILON){
                    continue;
                }

                if(t < minT || minT < 0.0f){
                    minT = t;
                    triangleIndex = int(i);

                    mat3 normalMatrix = mat3(
                        instance.normalMatrix[0].xyz,
                        instance.normalMatrix[1].xyz,
                        instance.normalMatrix[2].xyz
                    );
                    vec3 geometricNormal = normalize(normalMatrix * cross(v0v1, v0v2));

                    vec3 n0 = vertices[vertexOffset + indices[can]].normal.xyz;
                    vec3 n1 = vertices[vertexOffset + indices[can + 1u]].normal.xyz;
                    vec3 n2 = vertices[vertexOffset + indices[can + 2u]].normal.xyz;
                    vec3 smoothNormal = normalMatrix * ((n0 * (1.0 - u - v)) + (n1 * u) + (n2 * v));
                    float smoothLengthSquared = dot(smoothNormal, smoothNormal);

                    vec3 norm = geometricNormal;
                    if(smoothLengthSquared > 1e-12){
                        norm = smoothNormal * inversesqrt(smoothLengthSquared);
                        if(dot(norm, geometricNormal) < 0.0){
                            norm = -norm;
                        }
                    }
                    triangleNormal = norm;

                    vec2 uv0 = vec2(vertices[vertexOffset + indices[can]].position.w, vertices[vertexOffset + indices[can]].normal.w);
                    vec2 uv1 = vec2(vertices[vertexOffset + indices[can + 1u]].position.w, vertices[vertexOffset + indices[can + 1u]].normal.w);
                    vec2 uv2 = vec2(vertices[vertexOffset + indices[can + 2u]].position.w, vertices[vertexOffset + indices[can + 2u]].normal.w);
                    triangleUV = (uv0 * (1.0 - u - v)) + (uv1 * u) + (uv2 * v);
                }
            }
        }

        for(int i = 0; i < spheres.length(); i++){
            GPUSphere sphere = spheres[i];
            float radius = sphere.diameter * 0.5;
            vec3 L = sphere.position - currentOrigin;
            float tc = dot(L, currentDirection);
            float distanceSquared = dot(L, L) - (tc * tc);
            if(distanceSquared > (radius * radius)){
                continue;
            }
            float t1c = sqrt((radius * radius) - distanceSquared);
            float t1 = tc - t1c;
            if(t1 < EPSILON){
                // Origin is inside the sphere (e.g. a refracted ray); use the exit point.
                t1 = tc + t1c;
                if(t1 < EPSILON){
                    continue;
                }
            }

            if(t1 < minT || minT < 0.0f){
                minT = t1;
                sphereIndex = i;
                triangleIndex = -1; // Override triangles.
            }
        }

        hitPosition = currentOrigin + (currentDirection * minT);
        if(triangleIndex >= 0){
            hitNormal = triangleNormal;
            hitMaterial = instances[triangleIndex].material.x;
            hitColor = materialColor(hitMaterial, triangleUV, vec2(0.0), vec2(0.0)).rgb;
        }else if(sphereIndex >= 0){
            GPUSphere sphere = spheres[sphereIndex];

            hitNormal = normalize(hitPosition - sphere.position);
            hitMaterial = sphere.materialIndex;
            hitColor = materialColor(hitMaterial, sphereUV(hitNormal), vec2(0.0), vec2(0.0)).rgb;
        }else{
            return false;
        }
    }

    return true;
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
    }else{
        if(a.y >= a.z){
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
    }
    uv *= 0.5;
    uv += 0.5;

    return textureLod(side, uv, 0.0).rgb;
}

vec3 tracePath(inout uint seed, uint startMaterial, vec4 startColor, vec3 startPosition, vec3 startNormal){
    vec3 hitPosition = startPosition;
    vec3 hitNormal = normalize(startNormal);
    vec3 hitColor = startColor.rgb;
    uint hitMaterial = startMaterial;
    vec3 incomingDirection = normalize(startPosition - camera.position.xyz);

    vec3 radiance = vec3(0.0);
    vec3 throughput = vec3(1.0);

    for(int bounce = 0; bounce < MAX_REFLECTIONS; bounce++){
        int materialType = materials[hitMaterial].type;

        if(materialType == MATERIAL_EMISSIVE){
            radiance += throughput * hitColor * materials[hitMaterial].emissionStrength;
            break;
        }

        bool frontFace = dot(hitNormal, incomingDirection) <= 0.0;
        if(!frontFace){
            hitNormal = -hitNormal;
        }

        vec3 outDirection;
        vec3 offsetNormal = hitNormal;
        if(materialType == MATERIAL_DIALECTRIC){
            float ior = max(materials[hitMaterial].refractiveIndex, 1e-4);
            float eta = frontFace ? (1.0 / ior) : ior;
            float cosTheta = min(dot(-incomingDirection, hitNormal), 1.0);
            float sinTheta = sqrt(max(0.0, 1.0 - (cosTheta * cosTheta)));

            float r0 = (1.0 - eta) / (1.0 + eta);
            r0 *= r0;
            float reflectance = r0 + ((1.0 - r0) * pow(1.0 - cosTheta, 5.0));

            if((eta * sinTheta) > 1.0 || randomFloat(seed) < reflectance){
                outDirection = reflect(incomingDirection, hitNormal);
            }else{
                outDirection = refract(incomingDirection, hitNormal, eta);
                offsetNormal = -hitNormal; // Continue on the far side of the surface.
            }
            outDirection = normalize(outDirection);
        }else if(materialType == MATERIAL_SPECULAR){
            vec3 mirrorDirection = reflect(incomingDirection, hitNormal);
            outDirection = normalize(mirrorDirection + (materials[hitMaterial].roughness * randomNormal(seed)));
            if(dot(outDirection, hitNormal) <= 0.0){
                break; // Scattered into the surface.
            }
        }else if(materialType == MATERIAL_DIFFUSE){
            outDirection = cosineSampleHemisphere(hitNormal, seed);
        }else{
            outDirection = normalize(reflect(incomingDirection, hitNormal));
        }
        throughput *= hitColor;

        if(!traceScene(hitPosition + (offsetNormal * SURFACE_OFFSET), outDirection, hitPosition, hitNormal, hitColor, hitMaterial)){ 
            radiance += throughput * environmentColor(outDirection);
            break;
        }

        incomingDirection = outDirection;
    }

    return radiance;
}

vec3 toneMap(vec3 color){
    color *= EXPOSURE;
    return clamp((color * ((2.51 * color) + 0.03)) / ((color * ((2.43 * color) + 0.59)) + 0.14), 0.0, 1.0);
}

vec4 castRay(vec2 coord, uint startMaterial, vec4 startColor, vec3 startPosition, vec3 startNormal){
    uint seed = hash(floatBitsToUint(coord.x) ^ hash(floatBitsToUint(coord.y) ^ hash(frameIndex)));

    vec3 radiance = vec3(0.0);
    for(int i = 0; i < SAMPLES_PER_PIXEL; i++){
        radiance += tracePath(seed, startMaterial, startColor, startPosition, startNormal);
    }

    return vec4(toneMap(radiance / float(SAMPLES_PER_PIXEL)), startColor.a);
}