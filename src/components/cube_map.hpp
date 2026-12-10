#pragma once

#include <array>
#include <cstddef>
#include <cstdio>
#include <glad/gl.h>

#include "util/image.hpp"
#include "composites/material.hpp"

namespace engine{
    struct CubeMap{
        CubeMap(
            Image px,
            Image nx,
            Image py,
            Image ny,
            Image pz,
            Image nz
        );

        ~CubeMap();

        CubeMap(const CubeMap&) = delete;
        CubeMap& operator=(const CubeMap&) = delete;
        CubeMap(CubeMap&& other) noexcept;
        CubeMap& operator=(CubeMap&& other) noexcept;

        Image xPos;
        Image xNeg;
        Image yPos;
        Image yNeg;
        Image zPos;
        Image zNeg;

        // Ordered +X, -X, +Y, -Y, +Z, -Z.
        std::array<GLuint, 6> textureGLIds{};
        std::array<GLuint64, 6> textureHandles{};

        private:
        void release();
    };
}