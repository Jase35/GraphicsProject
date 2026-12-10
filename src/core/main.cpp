#include <cstring>

#include "app.hpp"

using namespace engine;

int main(int argc, char** argv){
    bool editorOpen = false;
    bool titleDebug = false;
    bool oneFrame = false;
    bool saveImage = false;

    for(int i = 1; i < argc; i++){
        char* arg = argv[i];

        if(strcmp(arg, "editor") == 0){
            editorOpen = true;
        }

        if(strcmp(arg, "fps") == 0){
            titleDebug = true;
        }

        if(strcmp(arg, "static") == 0){
            oneFrame = true;
        }

        if(strcmp(arg, "save") == 0){
            saveImage = true;
        }
    }

    App app{"Raytracer", editorOpen, titleDebug, oneFrame, saveImage};
    return app.run();
}