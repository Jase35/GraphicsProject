#pragma once

#include <filesystem>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <stdexcept>
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

#include "util/resource_pool.hpp"
#include "shader.hpp"
#include "util/image.hpp"

using namespace glm;

namespace engine{
    enum class MaterialType : int32_t{
        Diffuse = 0,
        Specular = 1,
        Dialectric = 2,
        Emissive = 3
    };

    // Must be called after a GL context is current.
    bool loadBindlessTextureFunctions();

    // Returns 0 if bindless textures are nor available.
    GLuint64 createBindlessTextureHandle(GLuint texture);
    void releaseBindlessTextureHandle(GLuint64 handle);

    struct Material{
        Material(Handle<Shader> shader, const vec4 baseColor, Image textureImage, MaterialType type = MaterialType::Diffuse, float emission = 1.0f, float roughness = 0.0f, float refractive = 1.5f);

        ~Material();

        Material(const Material&) = delete;
        Material& operator=(const Material&) = delete;
        Material(Material&& other) noexcept;
        Material& operator=(Material&& other) noexcept;

        Handle<Shader> shader{};
        vec4 baseColor{1.0f};
        MaterialType type = MaterialType::Diffuse;
        float emission = 1.0f;
        float roughness = 0.0f;
        float refractive = 1.5f;
        Image textureImage{};

        GLuint textureGLId = 0;
        GLuint64 textureHandle = 0;

        private:
        void release();
    };
}