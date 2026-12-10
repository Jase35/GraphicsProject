#include "cube_map.hpp"

namespace engine{
    namespace{
        void createFaceTexture(const Image& image, GLuint& textureGLId, GLuint64& textureHandle){
            if(!image.data){
                return;
            }

            glGenTextures(1, &textureGLId);
            glBindTexture(GL_TEXTURE_2D, textureGLId);

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

            glTexImage2D(
                GL_TEXTURE_2D,
                0,
                GL_RGBA,
                image.width,
                image.height,
                0,
                GL_RGBA,
                GL_UNSIGNED_BYTE,
                image.data
            );
            glGenerateMipmap(GL_TEXTURE_2D);

            textureHandle = createBindlessTextureHandle(textureGLId);
            if(textureHandle == 0){
                printf("Bindless textures unavailable; cube map face will be ignored.\n");
            }
        }
    }

    CubeMap::CubeMap(
        Image px,
        Image nx,
        Image py,
        Image ny,
        Image pz,
        Image nz
    ) : xPos(px), xNeg(nx), yPos(py), yNeg(ny), zPos(pz), zNeg(nz) {
        const Image* images[6] = { &xPos, &xNeg, &yPos, &yNeg, &zPos, &zNeg };
        for(size_t i = 0; i < 6; i++){
            createFaceTexture(*images[i], textureGLIds[i], textureHandles[i]);
        }
    }

    CubeMap::~CubeMap(){
        release();
    }

    void CubeMap::release(){
        for(size_t i = 0; i < 6; i++){
            if(textureHandles[i] != 0){
                releaseBindlessTextureHandle(textureHandles[i]);
                textureHandles[i] = 0;
            }
            if(textureGLIds[i] != 0){
                glDeleteTextures(1, &textureGLIds[i]);
                textureGLIds[i] = 0;
            }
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
        other.textureGLIds.fill(0);
        other.textureHandles.fill(0);
        other.xPos = other.xNeg = other.yPos = other.yNeg = other.zPos = other.zNeg = {};
    }

    CubeMap& CubeMap::operator=(CubeMap&& other) noexcept{
        if(this != &other){
            release();

            xPos = other.xPos;
            xNeg = other.xNeg;
            yPos = other.yPos;
            yNeg = other.yNeg;
            zPos = other.zPos;
            zNeg = other.zNeg;
            textureGLIds = other.textureGLIds;
            textureHandles = other.textureHandles;

            other.textureGLIds.fill(0);
            other.textureHandles.fill(0);
            other.xPos = other.xNeg = other.yPos = other.yNeg = other.zPos = other.zNeg = {};
        }
        return *this;
    }
}
