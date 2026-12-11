#include "cube_map.hpp"

namespace engine{
    CubeMap::CubeMap(
        Image px,
        Image nx,
        Image py,
        Image ny,
        Image pz,
        Image nz
    ) : xPos(px), xNeg(nx), yPos(py), yNeg(ny), zPos(pz), zNeg(nz) {
        Image faces[6] = { xPos, xNeg, yPos, yNeg, zPos, zNeg };
        for(int i = 0; i < 6; i++){
            if(!faces[i].data){
                continue;
            }

            glGenTextures(1, &textureGLIds[i]);
            glBindTexture(GL_TEXTURE_2D, textureGLIds[i]);

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

            glTexImage2D(
                GL_TEXTURE_2D,
                0,
                GL_RGBA,
                faces[i].width,
                faces[i].height,
                0,
                GL_RGBA,
                GL_UNSIGNED_BYTE,
                faces[i].data
            );
            glGenerateMipmap(GL_TEXTURE_2D);

            textureHandles[i] = createBindlessTextureHandle(textureGLIds[i]);
        }
    }

    CubeMap::~CubeMap(){
        for(int i = 0; i < 6; i++){
            releaseBindlessTextureHandle(textureHandles[i]);
            glDeleteTextures(1, &textureGLIds[i]);
        }
    }

    CubeMap::CubeMap(CubeMap&& other) noexcept :
        xPos(other.xPos),
        xNeg(other.xNeg),
        yPos(other.yPos),
        yNeg(other.yNeg),
        zPos(other.zPos),
        zNeg(other.zNeg),
        textureGLIds(other.textureGLIds),
        textureHandles(other.textureHandles)
    {
        for(int i = 0; i < 6; i++){
            other.textureGLIds[i] = 0;
            other.textureHandles[i] = 0;
        }
        other.xPos = {};
        other.xNeg = {};
        other.yPos = {};
        other.yNeg = {};
        other.zPos = {};
        other.zNeg = {};
    }

    CubeMap& CubeMap::operator=(CubeMap&& other) noexcept{
        if(this != &other){
            for(int i = 0; i < 6; i++){
                releaseBindlessTextureHandle(textureHandles[i]);
                glDeleteTextures(1, &textureGLIds[i]);
            }

            xPos = other.xPos;
            xNeg = other.xNeg;
            yPos = other.yPos;
            yNeg = other.yNeg;
            zPos = other.zPos;
            zNeg = other.zNeg;
            textureGLIds = other.textureGLIds;
            textureHandles = other.textureHandles;

            for(int i = 0; i < 6; i++){
                other.textureGLIds[i] = 0;
                other.textureHandles[i] = 0;
            }
            other.xPos = {};
            other.xNeg = {};
            other.yPos = {};
            other.yNeg = {};
            other.zPos = {};
            other.zNeg = {};
        }
        return *this;
    }
}