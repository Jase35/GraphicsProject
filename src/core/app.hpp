#pragma once

#include <iostream>
#include <deque>
#include <filesystem>
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <entt/entt.hpp>

#include "ecs_manager.hpp"
#include "window.hpp"
#include "input.hpp"
#include "util/editor.hpp"
#include "components/game_object.hpp"
#include "components/camera.hpp"
#include "util/debug.hpp"
#include "util/asset_loading.hpp"
#include "components/renderer.hpp"
#include "components/cube_map.hpp"

namespace engine{
    class App{
        public:
        static constexpr int DEFAULT_WIDTH = 1280;
        static constexpr int DEFAULT_HEIGHT = 720;
        static constexpr float MAX_FRAME_TIME = 0.5f;
        App(std::string appName, const bool editorOpen, const bool titleDebug, const bool oneFrame);
        int run();
        void update(float deltaTime);
        void loadScene();

        private:
        void runFrames();
        std::string appName;
        bool editorOpen;
        bool titleDebug;
        bool oneFrame;
        Scene scene;
        //entt::registry registry;
        //entt::entity firstRoot = entt::null; // First among equals (in depth).
        Window window{"Starting...", DEFAULT_WIDTH, DEFAULT_HEIGHT};
    };
}