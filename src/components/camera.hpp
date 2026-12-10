#pragma once

namespace engine{
    struct Camera{
        float near = 0.01f;
        float far = 1000.0f;
        float fov = 0.625f; // In radians.
    };
}