#include "renderer.hpp"

#include "core/ecs_manager.hpp"

namespace engine{

    Renderer::Renderer(Handle<Mesh> mesh, Handle<Material> material) : mesh(mesh), material(material) {}

    SphereRenderer::SphereRenderer(Handle<Material> material) : material(material) {}

    namespace render_system{
        GLuint resolutionUBO = 0;
        GLuint cameraUBO = 0;
        GLuint bonesSSBO = 0;
        GLuint instancesSSBO = 0;
        GLuint verticesSSBO = 0;
        GLuint indicesSSBO = 0;
        GLuint BVHNodesSSBO = 0;
        GLuint spheresSSBO = 0;
        GLuint materialsSSBO = 0;
        GLuint cubeMapsSSBO = 0;
        GLuint spheresVAO = 0;
        std::unique_ptr<Shader> skyboxShader;
        uint32_t frameIndex = 0;
        std::vector<InstanceData> instancesData;
        std::vector<GPUSphere> spheresData;
        std::vector<GPUMaterial> materialsData;
        std::vector<GPUCubeMap> cubeMapsData;

        struct GeometryRange{
            uint32_t vertexOffset = 0;
            uint32_t indexOffset = 0;
            uint32_t triangleCount = 0;
            uint32_t nodeOffset = 0;
            vec3 boundMin{0.0f};
            vec3 boundMax{0.0f};
        };

        std::vector<GeometryRange> meshRanges;
        uint32_t uploadedGeometryVersion = 0xFFFFFFFF;

        std::vector<uint64_t> sortedKeys;
        std::vector<uint32_t> sortedIndices;
        
        template<typename T>
        void uploadSSBO(GLuint buffer, const std::vector<T>& data, GLenum usage){
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
            glBufferData(
                GL_SHADER_STORAGE_BUFFER,
                data.size() * sizeof(T),
                data.data(),
                usage
            );
        }
        
        void uploadGeometry(Resources& resources){
            size_t meshCount = resources.meshes.size();
            meshRanges.assign(meshCount, {});

            std::vector<GPUVertex> vertices;
            std::vector<uint32_t> indices;
            std::vector<BVHNode> BVHNodes;

            for(size_t i = 0; i < meshCount; i++){
                Mesh* mesh = resources.meshes.get(static_cast<uint16_t>(i));
                if(mesh == nullptr){
                    continue;
                }

                GeometryRange& range = meshRanges[i];
                range.vertexOffset = static_cast<uint32_t>(vertices.size());
                range.indexOffset = static_cast<uint32_t>(indices.size());
                range.triangleCount = static_cast<uint32_t>(mesh->indices.size() / 3);
                range.nodeOffset = static_cast<uint32_t>(BVHNodes.size());
                range.boundMin = mesh->boundMin;
                range.boundMax = mesh->boundMax;

                // Pack UVs into w components.
                for(const Vertex& vertex : mesh->vertices){
                    vertices.push_back({
                        vec4(vertex.position, vertex.textureUV.x),
                        vec4(vertex.normal, vertex.textureUV.y)
                    });
                }

                indices.insert(indices.end(), mesh->indices.begin(), mesh->indices.end());
                BVHNodes.insert(BVHNodes.end(), mesh->nodes.begin(), mesh->nodes.end());
            }

            uploadSSBO(verticesSSBO, vertices, GL_STATIC_DRAW);
            uploadSSBO(indicesSSBO, indices, GL_STATIC_DRAW);
            uploadSSBO(BVHNodesSSBO, BVHNodes, GL_STATIC_DRAW);
        }

        void uploadMaterials(Resources& resources){
            size_t materialCount = resources.materials.size();
            materialsData.resize(materialCount);

            for(size_t i = 0; i < materialCount; i++){
                Material* material = resources.materials.get(static_cast<uint16_t>(i));
                if(material == nullptr){
                    materialsData[i] = {vec4(1.0f), 0, 1.0f, 0, 0.0f, 1.5f, {}};
                    continue;
                }

                GPUMaterial& gpuMaterial = materialsData[i];
                gpuMaterial.baseColor = material->baseColor;
                gpuMaterial.type = static_cast<int32_t>(material->type);
                gpuMaterial.emission = material->emission;
                gpuMaterial.colorTexture = material->textureHandle;
                gpuMaterial.roughness = material->roughness;
                gpuMaterial.refractive = material->refractive;
            }

            uploadSSBO(materialsSSBO, materialsData, GL_DYNAMIC_DRAW);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, materialsSSBO);
        }

        void uploadCubeMaps(Scene& scene){
            cubeMapsData.clear();

            for(auto [entity, cubeMap, gameObject] : scene.registry.view<CubeMap, GameObject>().each()){
                if(!gameObject.active){
                    continue;
                }

                cubeMapsData.push_back({
                    cubeMap.textureHandles[0],
                    cubeMap.textureHandles[1],
                    cubeMap.textureHandles[2],
                    cubeMap.textureHandles[3],
                    cubeMap.textureHandles[4],
                    cubeMap.textureHandles[5]
                });
            }

            uploadSSBO(cubeMapsSSBO, cubeMapsData, GL_DYNAMIC_DRAW);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 8, cubeMapsSSBO);
        }

        void uploadSpheres(Scene& scene){
            spheresData.clear();

            for(auto [entity, sphereRenderer, gameObject] : scene.registry.view<SphereRenderer, GameObject>().each()){
                if(!gameObject.active){
                    continue;
                }

                if(scene.resources.materials.get(sphereRenderer.material) == nullptr){
                    continue;
                }

                const mat4& transform = gameObject.globalTransform;
                float sx = length(vec3(transform[0]));
                float sy = length(vec3(transform[1]));
                float sz = length(vec3(transform[2]));
                float radius = max(sx, max(sy, sz));

                mat4 rotation = mat4(
                    vec4(vec3(transform[0]) / sx, 0.0f),
                    vec4(vec3(transform[1]) / sy, 0.0f),
                    vec4(vec3(transform[2]) / sz, 0.0f),
                    vec4(0.0f, 0.0f, 0.0f, 1.0f)
                );

                spheresData.push_back({
                    vec3(transform[3]),
                    2.0f * radius,
                    sphereRenderer.material.index,
                    {0, 0, 0},
                    rotation
                });
            }

            // Sort by material.
            std::sort(
                spheresData.begin(),
                spheresData.end(),
                [](const GPUSphere& a, const GPUSphere& b){
                    return a.materialIndex < b.materialIndex;
                }
            );

            uploadSSBO(spheresSSBO, spheresData, GL_DYNAMIC_DRAW);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, spheresSSBO);
        }

        void renderSpheres(Scene& scene){
            size_t sphereCount = spheresData.size();
            if(sphereCount == 0){
                return;
            }

            glBindVertexArray(spheresVAO);

            uint32_t lastShaderId = 0x10000;
            for(size_t start = 0; start < sphereCount;){
                uint32_t materialId = spheresData[start].materialIndex;
                size_t end = start + 1;
                while(end < sphereCount && spheresData[end].materialIndex == materialId){
                    end++;
                }

                Material* material = scene.resources.materials.get(static_cast<uint16_t>(materialId));
                if(material == nullptr){
                    start = end;
                    continue;
                }

                Shader* shader = scene.resources.shaders.get(material->shader);
                if(shader == nullptr){
                    start = end;
                    continue;
                }

                if(material->shader.index != lastShaderId){
                    shader->bind();
                    lastShaderId = material->shader.index;
                }

                glUniform1ui(INSTANCE_OFFSET_LOCATION, static_cast<GLuint>(start));
                glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(end - start));

                start = end;
            }

            glBindVertexArray(0);
        }

        void renderSkybox(){
            if(!skyboxShader){
                skyboxShader = std::make_unique<Shader>(
                    std::filesystem::current_path() / "res" / "shaders" / "skybox.vert",
                    std::filesystem::current_path() / "res" / "shaders" / "skybox.frag"
                );
            }

            skyboxShader->bind();
            glBindVertexArray(spheresVAO);

            glDepthFunc(GL_LEQUAL);
            glDepthMask(GL_FALSE);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LESS);

            glBindVertexArray(0);
        }

        void sortRenderList(const std::vector<uint64_t>& keys){
            size_t count = keys.size();
            sortedKeys = keys;
            sortedIndices.resize(count);
            for(size_t i = 0; i < count; i++){
                sortedIndices[i] = static_cast<uint32_t>(i);
            }

            if(count <= 1){
                return;
            }

            std::vector<uint64_t> tempKeys(count);
            std::vector<uint32_t> tempIndices(count);

            for(int byte = 0; byte < 8; byte++){
                int shift = byte * 8;
                size_t counts[256] = {0};

                for(size_t i = 0; i < count; i++){
                    uint8_t bucket = (sortedKeys[i] >> shift) & 0xFF;
                    counts[bucket]++;
                }

                for(int i = 1; i < 256; i++){
                    counts[i] += counts[i - 1];
                }

                for(int i = static_cast<int>(count) - 1; i >= 0; i--){
                    uint8_t bucket = (sortedKeys[i] >> shift) & 0xFF;
                    counts[bucket]--;
                    tempKeys[counts[bucket]] = sortedKeys[i];
                    tempIndices[counts[bucket]] = sortedIndices[i];
                }

                sortedKeys = tempKeys;
                sortedIndices = tempIndices;
            }
        }

        void renderInstances(Scene& scene);

        void render(Scene& scene, const ivec2& resolution, const float& aspectRatio){
            mat4 viewMatrix = mat4(1.0f);
            mat4 projectionMatrix = mat4(1.0f);
            vec4 cameraPosition = vec4(0.0f, 0.0f, 0.0f, 1.0f);
            bool found = false;
            for(auto [entity, camera, gameObject] : scene.registry.view<Camera, GameObject>().each()){
                if(gameObject.active){ // TODO change condition.

                    viewMatrix = inverse(gameObject.globalTransform);
                    cameraPosition = vec4(vec3(gameObject.globalTransform[3]), 1.0f);

                    float fovTan = std::tan(camera.fov / 2.0f);
                    projectionMatrix = mat4(
                        vec4(
                            1.0f / (aspectRatio * fovTan),
                            0.0f, 0.0f, 0.0f
                        ),
                        vec4(
                            0.0f,
                            1.0f / fovTan,
                            0.0f, 0.0f
                        ),
                        vec4(
                            0.0f, 0.0f,
                            -((camera.far + camera.near) / (camera.far - camera.near)),
                            -1.0f
                        ),
                        vec4(
                            0.0f, 0.0f,
                            -((2.0f * camera.far * camera.near) / (camera.far - camera.near)),
                            0.0f
                        )
                    );

                    found = true;
                    break;
                }
            }

            if(!found){
                // TODO print a warning or something.
                return;
            }
            
            if(cameraUBO == 0){
                glGenBuffers(1, &resolutionUBO);
                glBindBuffer(GL_UNIFORM_BUFFER, resolutionUBO);
                glBufferData(GL_UNIFORM_BUFFER, 2 * sizeof(ivec4), NULL, GL_DYNAMIC_DRAW);

                glGenBuffers(1, &cameraUBO);
                glBindBuffer(GL_UNIFORM_BUFFER, cameraUBO);
                glBufferData(GL_UNIFORM_BUFFER, (2 * sizeof(mat4)) + sizeof(vec4), NULL, GL_DYNAMIC_DRAW);

                glGenBuffers(1, &bonesSSBO);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, bonesSSBO);
                glBufferData(GL_SHADER_STORAGE_BUFFER, MAX_BONES * sizeof(mat4), NULL, GL_DYNAMIC_DRAW);

                glGenBuffers(1, &instancesSSBO);
                glGenBuffers(1, &verticesSSBO);
                glGenBuffers(1, &indicesSSBO);
                glGenBuffers(1, &spheresSSBO);
                glGenBuffers(1, &materialsSSBO);
                glGenBuffers(1, &cubeMapsSSBO);
                glGenBuffers(1, &BVHNodesSSBO);
                glGenVertexArrays(1, &spheresVAO);
            }
            const mat4 cameraMatrices[2] = { viewMatrix, projectionMatrix };

            glBindBuffer(GL_UNIFORM_BUFFER, resolutionUBO);
            glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ivec2), value_ptr(resolution));
            
            glBufferSubData(GL_UNIFORM_BUFFER, sizeof(ivec4), sizeof(uint32_t), &frameIndex);
            frameIndex++;
            glBindBufferBase(GL_UNIFORM_BUFFER, 0, resolutionUBO);

            glBindBuffer(GL_UNIFORM_BUFFER, cameraUBO);
            glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(cameraMatrices), cameraMatrices);
            glBufferSubData(GL_UNIFORM_BUFFER, sizeof(cameraMatrices), sizeof(vec4), value_ptr(cameraPosition));
            glBindBufferBase(GL_UNIFORM_BUFFER, 1, cameraUBO);

            std::array<mat4, MAX_BONES> boneMatrices;
            boneMatrices.fill(mat4(1.0f));

            glBindBuffer(GL_SHADER_STORAGE_BUFFER, bonesSSBO);
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, boneMatrices.size() * sizeof(mat4), boneMatrices.data());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, bonesSSBO);

            if(uploadedGeometryVersion != scene.resources.meshes.currentVersion()){
                uploadedGeometryVersion = scene.resources.meshes.currentVersion();
                uploadGeometry(scene.resources);
            }

            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, verticesSSBO);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, indicesSSBO);

            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, BVHNodesSSBO);

            uploadMaterials(scene.resources);
            uploadCubeMaps(scene);
            uploadSpheres(scene);

            uint32_t sphereCount = static_cast<uint32_t>(spheresData.size());
            glBindBuffer(GL_UNIFORM_BUFFER, resolutionUBO);
            glBufferSubData(GL_UNIFORM_BUFFER, sizeof(ivec2) + sizeof(uint32_t), sizeof(uint32_t), &sphereCount);

            sortRenderList(scene.renderList.keys);
            size_t renderCount = sortedKeys.size();

            const std::vector<mat4>& transforms = scene.renderList.transforms;
            instancesData.resize(renderCount);
            for(size_t i = 0; i < renderCount; i++){
                const mat4& transform = transforms[sortedIndices[i]];
                InstanceData& instance = instancesData[i];
                instance.modelMatrix = transform;
                instance.inverseModelMatrix = inverse(transform);

                mat3 normalMatrix = transpose(inverse(mat3(transform)));
                instance.normalMatrix[0] = vec4(normalMatrix[0], 0.0f);
                instance.normalMatrix[1] = vec4(normalMatrix[1], 0.0f);
                instance.normalMatrix[2] = vec4(normalMatrix[2], 0.0f);

                uint16_t meshId = static_cast<uint16_t>(sortedKeys[i] >> 8);
                uint16_t materialId = static_cast<uint16_t>(sortedKeys[i] >> 24);
                instance.material = uvec4(materialId, 0u, 0u, 0u);

                if(meshId < meshRanges.size()){
                    const GeometryRange& range = meshRanges[meshId];
                    instance.geometry = uvec4(range.vertexOffset, range.indexOffset, range.triangleCount, range.nodeOffset);

                    // Local bounding box corners into world space.
                    vec3 minB = range.boundMin;
                    vec3 maxB = range.boundMax;
                    vec3 corners[8] = {
                        vec3(minB.x, minB.y, minB.z),
                        vec3(maxB.x, minB.y, minB.z),
                        vec3(minB.x, maxB.y, minB.z),
                        vec3(maxB.x, maxB.y, minB.z),
                        vec3(minB.x, minB.y, maxB.z),
                        vec3(maxB.x, minB.y, maxB.z),
                        vec3(minB.x, maxB.y, maxB.z),
                        vec3(maxB.x, maxB.y, maxB.z)
                    };

                    vec3 bMin(std::numeric_limits<float>::max());
                    vec3 bMax(std::numeric_limits<float>::lowest());
                    for(int c = 0; c < 8; c++){
                        vec3 worldCorner = vec3(transform * vec4(corners[c], 1.0f));
                        bMin = min(bMin, worldCorner);
                        bMax = max(bMax, worldCorner);
                    }

                    instance.boundMin = vec4(bMin, 0.0f);
                    instance.boundMax = vec4(bMax, 0.0f);
                }else{
                    instance.geometry = uvec4(0);
                    instance.boundMin = vec4(0.0f);
                    instance.boundMax = vec4(0.0f);
                }
            }

            uploadSSBO(instancesSSBO, instancesData, GL_DYNAMIC_DRAW);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, instancesSSBO);

            const uint32_t instanceCount = static_cast<uint32_t>(renderCount);
            glBindBuffer(GL_UNIFORM_BUFFER, resolutionUBO);
            glBufferSubData(GL_UNIFORM_BUFFER, sizeof(ivec2), sizeof(uint32_t), &instanceCount);

            glEnable(GL_SCISSOR_TEST);
            for(GLint y = 0; y < resolution.y; y += RENDER_TILE_SIZE){
                for(GLint x = 0; x < resolution.x; x += RENDER_TILE_SIZE){
                    glScissor(x, y, RENDER_TILE_SIZE, RENDER_TILE_SIZE);
                    renderInstances(scene);
                    glFinish();
                }
            }
            glDisable(GL_SCISSOR_TEST);
        }

        void renderInstances(Scene& scene){
            renderSpheres(scene);

            size_t renderCount = sortedKeys.size();
            if(renderCount == 0){
                renderSkybox();
                return;
            }
            
            uint32_t lastShaderId = 0x10000, lastMaterialId = 0x10000, lastMeshId = 0x10000;
            GLsizei indicesSize = 0;
            for(size_t start = 0; start < renderCount;){
                const uint64_t batchKey = sortedKeys[start] >> 8;
                size_t end = start + 1;
                while(end < renderCount && (sortedKeys[end] >> 8) == batchKey){
                    end++;
                }

                //uint16_t layerId = static_cast<uint16_t>(batchKey >> 56);
                uint16_t shaderId = static_cast<uint16_t>(batchKey >> 32);
                uint16_t materialId = static_cast<uint16_t>(batchKey >> 16);
                uint16_t meshId = static_cast<uint16_t>(batchKey);

                if(shaderId != lastShaderId){
                    Shader* shader = scene.resources.shaders.get(shaderId);
                    if(shader == nullptr){
                        start = end;
                        continue;
                    }
                    shader->bind();

                    lastShaderId = shaderId;
                }

                if(materialId != lastMaterialId){
                    if(scene.resources.materials.get(materialId) == nullptr){
                        start = end;
                        continue;
                    }
                    
                    lastMaterialId = materialId;
                }

                if(meshId != lastMeshId){
                    Mesh* mesh = scene.resources.meshes.get(meshId);
                    if(mesh == nullptr){
                        start = end;
                        continue;
                    }
                    mesh->bind();

                    indicesSize = mesh->indexCount;

                    lastMeshId = meshId;
                }

                glUniform1ui(
                    INSTANCE_OFFSET_LOCATION, 
                    static_cast<GLuint>(start)
                );

                glDrawElementsInstanced(
                    GL_TRIANGLES,
                    indicesSize,
                    GL_UNSIGNED_INT,
                    nullptr,
                    static_cast<GLsizei>(end - start)
                );

                start = end;
            }

            renderSkybox();
        }

        void shutdown(){
            glDeleteBuffers(1, &resolutionUBO);
            glDeleteBuffers(1, &cameraUBO);
            glDeleteBuffers(1, &bonesSSBO);
            glDeleteBuffers(1, &instancesSSBO);
            glDeleteBuffers(1, &verticesSSBO);
            glDeleteBuffers(1, &indicesSSBO);
            glDeleteBuffers(1, &spheresSSBO);
            glDeleteBuffers(1, &materialsSSBO);
            glDeleteBuffers(1, &BVHNodesSSBO);
            glDeleteBuffers(1, &cubeMapsSSBO);
            glDeleteVertexArrays(1, &spheresVAO);
        }
    }
}