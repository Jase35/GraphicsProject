#include "material.hpp"

namespace engine{
    // Loaded manually since glad was generated without bindless textures.
    static GLuint64 (APIENTRY *glGetTextureHandle)(GLuint) = nullptr;
    static void (APIENTRY *glMakeTextureHandleResident)(GLuint64) = nullptr;
    static void (APIENTRY *glMakeTextureHandleNonResident)(GLuint64) = nullptr;

    bool loadBindlessTexture(){
        if(!glfwExtensionSupported("GL_ARB_bindless_texture")){
            return false;
        }

        glGetTextureHandle = (decltype(glGetTextureHandle))glfwGetProcAddress("glGetTextureHandleARB");
        glMakeTextureHandleResident = (decltype(glMakeTextureHandleResident))glfwGetProcAddress("glMakeTextureHandleResidentARB");
        glMakeTextureHandleNonResident = (decltype(glMakeTextureHandleNonResident))glfwGetProcAddress("glMakeTextureHandleNonResidentARB");

        return glGetTextureHandle && glMakeTextureHandleResident && glMakeTextureHandleNonResident;
    }

    GLuint64 createBindlessTextureHandle(GLuint texture){
        GLuint64 handle = glGetTextureHandle(texture);
        glMakeTextureHandleResident(handle);
        return handle;
    }

    void releaseBindlessTextureHandle(GLuint64 handle){
        if(handle != 0){
            glMakeTextureHandleNonResident(handle);
        }
    }

    Material::Material(
        Handle<Shader> shader,
        const vec4 baseColor, 
        Image textureImage,
        MaterialType type,
        float emission,
        float roughness,
        float refractive
    ) : shader(shader), baseColor(baseColor), type(type), emission(emission), roughness(roughness), refractive(refractive), textureImage(textureImage) {
        if(textureImage.data){
            glGenTextures(1, &textureGLId);
            glBindTexture(GL_TEXTURE_2D, textureGLId);

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

            glTexImage2D(
                GL_TEXTURE_2D, 
                0, 
                GL_RGBA, 
                textureImage.width, 
                textureImage.height, 
                0, 
                GL_RGBA, 
                GL_UNSIGNED_BYTE, 
                textureImage.data
            );
            glGenerateMipmap(GL_TEXTURE_2D);

            textureHandle = createBindlessTextureHandle(textureGLId);
        }
    }

    Material::~Material(){
        releaseBindlessTextureHandle(textureHandle);
        glDeleteTextures(1, &textureGLId);
    }

    Material::Material(Material&& other) noexcept : 
        shader(other.shader),
        baseColor(other.baseColor),
        type(other.type),
        emission(other.emission),
        roughness(other.roughness),
        refractive(other.refractive),
        textureImage(other.textureImage),
        textureGLId(other.textureGLId),
        textureHandle(other.textureHandle)
    {
        other.textureGLId = 0;
        other.textureHandle = 0;
        other.textureImage = {};
    }

    Material& Material::operator=(Material&& other) noexcept{
        if(this != &other){
            releaseBindlessTextureHandle(textureHandle);
            glDeleteTextures(1, &textureGLId);

            shader = other.shader;
            baseColor = other.baseColor;
            type = other.type;
            emission = other.emission;
            roughness = other.roughness;
            refractive = other.refractive;
            textureImage = other.textureImage;
            textureGLId = other.textureGLId;
            textureHandle = other.textureHandle;

            other.textureGLId = 0;
            other.textureHandle = 0;
            other.textureImage = {};
        }
        return *this;
    }
}