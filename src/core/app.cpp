#include "app.hpp"

#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

namespace engine{
    App::App(std::string appName, const bool editorOpen, const bool titleDebug, const bool oneFrame, const bool saveImage) : appName(appName), editorOpen(editorOpen), titleDebug(titleDebug), oneFrame(oneFrame), saveImage(saveImage) {}

    int App::run(){
        if(!gladLoadGL((GLADloadfunc)glfwGetProcAddress)){
            printf("Failed to initialize GLAD.\n");
            return -1;
        }

        if(!loadBindlessTextureFunctions()){
            printf("GL_ARB_bindless_texture is not supported.\n");
            return -1;
        }

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
        glEnable(GL_MULTISAMPLE);

        if(editorOpen){
            editor::initialize(window);
        }

        ecs_manager::initialize();

        loadScene();

        if(saveImage){
            const std::filesystem::path savePath = std::filesystem::current_path() / "render.png";
            if(saveRender(savePath, SAVE_WIDTH, SAVE_HEIGHT)){
                printf("Saved to %s\n", savePath.string().c_str());
            }else{
                printf("Failed to save render to %s\n", savePath.string().c_str());
            }
        }

        runFrames();

        if(editorOpen){
            editor::shutdown();
        }

        render_system::shutdown();
        scene.clear();

        return 0;
    }

    void App::runFrames(){
        int ticks = 0;
        float tickTimer = 0.0f;
        double lastTime = glfwGetTime();
        window.setTitle(appName);
        bool firstFrame = true;
        while(window.isRunning()){
            if(!oneFrame){
                glfwPollEvents();
            }else{
                glfwWaitEvents();
            }
            
            bool resized = window.checkResized();

            if(!oneFrame || (firstFrame || resized)){
                float deltaTime = 0.0f;
                if(!oneFrame){
                    double currentTime = glfwGetTime();
                    deltaTime = static_cast<float>(currentTime - lastTime);
                    if(deltaTime > MAX_FRAME_TIME){
                        // Prevent spiraling.
                        deltaTime = MAX_FRAME_TIME;
                    }
                    lastTime = currentTime;
                }

                //window.check();

                input::update(scene, window, deltaTime);

                glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                update(deltaTime);

                if(editorOpen){
                    editor::update(scene);
                }

                if(titleDebug){
                    ticks++;
                    tickTimer += deltaTime;
                    if(tickTimer >= 1.0f){
                        window.setTitle(appName + " [" + std::to_string(ticks) + " FPS]");
                        ticks = 0;
                        tickTimer = 0.0f;
                    }
                }

                window.swapBuffers();

                firstFrame = false;
            }
        }
    }

    void App::loadScene(){
        scene = Scene{};

        // TODO maybe change to be dynamic. In the mean time, nothing above here should be touched.

        /*Handle<Mesh> mesh = scene.resources.meshes.add(asset_loading::importMesh_fromFirstGLB(
            std::filesystem::current_path() / "res" / "models" / "miku.glb"
        ));*/

        Handle<Shader> shader = scene.resources.shaders.add(Shader(
            std::filesystem::current_path() / "res" / "shaders" / "mesh.vert",
            std::filesystem::current_path() / "res" / "shaders" / "mesh.frag"
        ));

        //Handle<Material> material = scene.resources.materials.add(Material(shader, vec4(1.0f, 1.0f, 1.0f, 1.0f), true, 0));

        Handle<Prefab> prefab = scene.resources.prefabs.add(asset_loading::importRootEntity_fromGLB(
            std::filesystem::current_path() / "res" / "models" / "cube.glb",
            scene.resources,
            shader
        ));

        scene.firstRoot = scene.registry.create();
        GameObject& firstGameObject = scene.registry.emplace<GameObject>(scene.firstRoot, "Camera");
        scene.registry.emplace<Camera>(scene.firstRoot);
        firstGameObject.position = vec3(0.0f, 0.0f, 1.0f); // May need to make positive.

        //entt::entity secondEntity = asset_loading::importRootEntity_fromWholeGLB(scene, path);
        /*entt::entity secondEntity = scene.registry.create();
        GameObject& secondGameObject = scene.registry.emplace<GameObject>(secondEntity, "Second");
        scene.registry.emplace<Renderer>(secondEntity, mesh, material);
        game_object_system::setParent(scene, secondEntity, entt::null);
        secondGameObject.scale = vec3(0.01f);
        secondGameObject.position = vec3(0.0f, 0.0f, -5.0f);
        secondGameObject.rotation.x = 1.57f;*/

        Handle<Shader> sphereShader = scene.resources.shaders.add(
            Shader(
                std::filesystem::current_path() / "res" / "shaders" / "sphere.vert",
                std::filesystem::current_path() / "res" / "shaders" / "sphere.frag"
            )
        );

        {
            entt::entity secondEntity = scene.registry.create();
            GameObject& secondGameObject = scene.registry.emplace<GameObject>(secondEntity, "Sphere");
            scene.registry.emplace<SphereRenderer>(secondEntity, scene.resources.materials.add(
                Material(
                    sphereShader,
                    vec4{1.0f, 1.0f, 1.0f, 1.0f},
                    asset_loading::importImage(
                        std::filesystem::current_path() / "res" / "textures" / "tree.jpg"
                    )
                )
            ));
            game_object_system::setParent(scene, secondEntity, entt::null);
            secondGameObject.position = vec3(2.0f, 1.0f, -10.0f);
        }

        {
            entt::entity secondEntity = scene.registry.create();
            GameObject& secondGameObject = scene.registry.emplace<GameObject>(secondEntity, "Sphere");
            scene.registry.emplace<SphereRenderer>(secondEntity, scene.resources.materials.add(
                Material(
                    sphereShader,
                    vec4{0.0f, 1.0f, 0.5f, 1.0f},
                    Image{},
                    MaterialType::Emissive,
                    40.0f
                )
            ));
            game_object_system::setParent(scene, secondEntity, entt::null);
            secondGameObject.position = vec3(-2.0f, 1.0f, -15.0f);
        }

        {
            entt::entity secondEntity = scene.registry.create();
            GameObject& secondGameObject = scene.registry.emplace<GameObject>(secondEntity, "Sphere");
            scene.registry.emplace<SphereRenderer>(secondEntity, scene.resources.materials.add(
                Material(
                    sphereShader,
                    vec4{0.5f, 1.0f, 0.0f, 1.0f},
                    Image{}
                )
            ));
            game_object_system::setParent(scene, secondEntity, entt::null);
            secondGameObject.position = vec3(0.0f, 2.0f, -12.0f);
        }

        {
            entt::entity secondEntity = scene.registry.create();
            GameObject& secondGameObject = scene.registry.emplace<GameObject>(secondEntity, "Mirror Sphere");
            scene.registry.emplace<SphereRenderer>(secondEntity, scene.resources.materials.add(
                Material(
                    sphereShader,
                    vec4{0.9f, 0.9f, 0.9f, 1.0f},
                    asset_loading::importImage(
                        std::filesystem::current_path() / "res" / "textures" / "tree.jpg"
                    ),
                    MaterialType::Specular,
                    1.0f,
                    0.05f
                )
            ));
            game_object_system::setParent(scene, secondEntity, entt::null);
            secondGameObject.position = vec3(-3.0f, -1.5f, -11.0f);
        }

        {
            entt::entity secondEntity = scene.registry.create();
            GameObject& secondGameObject = scene.registry.emplace<GameObject>(secondEntity, "Glass Sphere");
            scene.registry.emplace<SphereRenderer>(secondEntity, scene.resources.materials.add(
                Material(
                    sphereShader,
                    vec4{1.0f, 1.0f, 1.0f, 1.0f},
                    Image{},
                    MaterialType::Dialectric,
                    1.0f,
                    0.0f,
                    1.5f
                )
            ));
            game_object_system::setParent(scene, secondEntity, entt::null);
            secondGameObject.position = vec3(1.5f, -1.0f, -8.0f);
        }

        {
            entt::entity entity = scene.registry.create();
            GameObject& gameObject = scene.registry.emplace<GameObject>(entity, "Cube Map");
            scene.registry.emplace<CubeMap>(entity, CubeMap(
                asset_loading::importImage(
                    std::filesystem::current_path() / "res" / "textures" / "skybox" / "px.png"
                ),
                asset_loading::importImage(
                    std::filesystem::current_path() / "res" / "textures" / "skybox" / "nx.png"
                ),
                asset_loading::importImage(
                    std::filesystem::current_path() / "res" / "textures" / "skybox" / "py.png"
                ),
                asset_loading::importImage(
                    std::filesystem::current_path() / "res" / "textures" / "skybox" / "ny.png"
                ),
                asset_loading::importImage(
                    std::filesystem::current_path() / "res" / "textures" / "skybox" / "pz.png"
                ),
                asset_loading::importImage(
                    std::filesystem::current_path() / "res" / "textures" / "skybox" / "nz.png"
                )
            ));
            game_object_system::setParent(scene, entity, entt::null);
        }

        size_t ITERATIONS = 1;
        Prefab* prefabResource = scene.resources.prefabs.get(prefab);
        for(size_t i = 0; i < ITERATIONS; i++){
        //    /*entt::entity newEntity = scene.registry.create();
        //    GameObject& newGameObject = scene.registry.emplace<GameObject>(newEntity, "New");
        //    scene.registry.emplace<Renderer>(newEntity, mesh, material, shader);
        //    game_object_system::setParent(scene, newEntity, entt::null);
        //    newGameObject.scale = vec3(0.0075f);
        //    newGameObject.position = vec3(0.0f, 0.0f, -5.0f);
        //    newGameObject.rotation.x = (((float)i) / ITERATIONS) * 6.28f;*/
            entt::entity newEntity = scene.instantiate(*prefabResource);
            GameObject& gameObject = scene.registry.get<GameObject>(newEntity);
            gameObject.scale = vec3(1.0f);
            //gameObject.scale = vec3(0.0075f);
            gameObject.position = vec3(0.0f, 0.0f, -5.0f);
            gameObject.rotation.z = 1.57f;
            gameObject.rotation.x = (((float)i) / ITERATIONS) * 6.28f;
        }

        //entt::entity thirdEntity = asset_loading::importRootEntity_fromWholeGLB(scene, path);
        /*entt::entity thirdEntity = scene.registry.create();
        GameObject& thirdGameObject = scene.registry.emplace<GameObject>(thirdEntity, "Third");
        scene.registry.emplace<Renderer>(thirdEntity, mesh, material);
        game_object_system::setParent(scene, thirdEntity, secondEntity);
        thirdGameObject.scale = vec3(0.5f);
        thirdGameObject.position = vec3(1.0f, 0.0f, 0.0f);*/
    }

    bool App::saveRender(const std::filesystem::path& path, int width, int height){
        GLint maxSamples = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        const GLsizei samples = std::min<GLint>(Window::MSAA_SAMPLES, maxSamples);

        GLuint msFBO = 0, msColor = 0, msDepth = 0;
        glGenFramebuffers(1, &msFBO);
        glGenRenderbuffers(1, &msColor);
        glGenRenderbuffers(1, &msDepth);

        glBindFramebuffer(GL_FRAMEBUFFER, msFBO);
        glBindRenderbuffer(GL_RENDERBUFFER, msColor);

        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width, height);
        glFramebufferRenderbuffer(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0,
            GL_RENDERBUFFER,
            msColor
        );
        glBindRenderbuffer(GL_RENDERBUFFER, msDepth);
        glRenderbufferStorageMultisample(
            GL_RENDERBUFFER, 
            samples, 
            GL_DEPTH24_STENCIL8,
            width,
            height
        );
        glFramebufferRenderbuffer(
            GL_FRAMEBUFFER, 
            GL_DEPTH_STENCIL_ATTACHMENT, 
            GL_RENDERBUFFER,
            msDepth
        );
        const bool msComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

        GLuint resolveFBO = 0, resolveColor = 0;
        glGenFramebuffers(1, &resolveFBO);
        glGenRenderbuffers(1, &resolveColor);
        glBindFramebuffer(GL_FRAMEBUFFER, resolveFBO);
        glBindRenderbuffer(GL_RENDERBUFFER, resolveColor);
        
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, resolveColor);
        const bool resolveComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

        bool result = false;
        if(msComplete && resolveComplete){
            glBindFramebuffer(GL_FRAMEBUFFER, msFBO);
            glViewport(0, 0, width, height);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            game_object_system::prerender(scene);
            render_system::render(
                scene, 
                ivec2(width, height), 
                static_cast<float>(width) / static_cast<float>(height)
            );

            glBindFramebuffer(GL_READ_FRAMEBUFFER, msFBO);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFBO);
            glBlitFramebuffer(
                0, 
                0, 
                width, 
                height, 
                0, 
                0, 
                width,
                height,
                GL_COLOR_BUFFER_BIT,
                GL_NEAREST
            );

            std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, resolveFBO);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());

            stbi_flip_vertically_on_write(1);
            result = stbi_write_png(
                path.string().c_str(), 
                width, 
                height, 
                3,
                pixels.data(), 
                width * 3
            ) != 0;
            stbi_flip_vertically_on_write(0);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);

        glDeleteFramebuffers(1, &msFBO);
        glDeleteFramebuffers(1, &resolveFBO);
        glDeleteRenderbuffers(1, &msColor);
        glDeleteRenderbuffers(1, &msDepth);

        glDeleteRenderbuffers(1, &resolveColor);

        const ivec2 resolution = window.getResolution();
        glViewport(0, 0, resolution.x, resolution.y);

        return result;
    }

    void App::update(float deltaTime){
        game_object_system::prerender(scene);

        render_system::render(scene, window.getResolution(), window.getAspectRatio());
    }
}