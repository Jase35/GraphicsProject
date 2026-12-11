#include "mesh.hpp"

namespace engine{
    namespace{
        struct TriData{
            uint32_t i0, i1, i2;
            vec3 cent;
            vec3 boundMin, boundMax;
        };

        void buildBVHNode(
            std::vector<BVHNode>& nodes,
            std::vector<TriData>& tris,
            std::atomic<uint32_t>& nextNode,
            uint32_t nodeIndex,
            uint32_t first,
            uint32_t count,
            uint32_t depth
        ){
            vec3 bMin(std::numeric_limits<float>::max());
            vec3 bMax(std::numeric_limits<float>::lowest());
            vec3 cMin(std::numeric_limits<float>::max());
            vec3 cMax(std::numeric_limits<float>::lowest());

            for(uint32_t i = first; i < first + count; i++){
                bMin = min(bMin, tris[i].boundMin);
                bMax = max(bMax, tris[i].boundMax);
                cMin = min(cMin, tris[i].cent);
                cMax = max(cMax, tris[i].cent);
            }

            nodes[nodeIndex].boundMin = bMin;
            nodes[nodeIndex].boundMax = bMax;

            vec3 ext = cMax - cMin;
            int axis = 0;
            if(ext.y >= ext.x){
                axis = 1;
            }
            if(ext.z >= ext[axis]){
                axis = 2;
            }

            if(count <= BVH_LEAF_SIZE || depth >= BVH_MAX_DEPTH || ext[axis] <= 0.0f){
                nodes[nodeIndex].leftVsStart = first;
                nodes[nodeIndex].count = count;
                return;
            }

            uint32_t mid = first + (count / 2);
            std::nth_element(
                tris.begin() + first,
                tris.begin() + mid,
                tris.begin() + first + count,
                [axis](const TriData& a, const TriData& b){
                    return a.cent[axis] < b.cent[axis];
                }
            );

            uint32_t leftIndex = nextNode.fetch_add(2);
            nodes[nodeIndex].leftVsStart = leftIndex;
            nodes[nodeIndex].count = 0;

            uint32_t leftCount = mid - first;
            uint32_t rightCount = first + count - mid;

            if(depth < 2 && count >= 4096){
                std::thread t(
                    buildBVHNode,
                    std::ref(nodes),
                    std::ref(tris),
                    std::ref(nextNode),
                    leftIndex,
                    first,
                    leftCount,
                    depth + 1
                );
                buildBVHNode(nodes, tris, nextNode, leftIndex + 1, mid, rightCount, depth + 1);
                t.join();
            }else{
                buildBVHNode(nodes, tris, nextNode, leftIndex, first, leftCount, depth + 1);
                buildBVHNode(nodes, tris, nextNode, leftIndex + 1, mid, rightCount, depth + 1);
            }
        }
    }

    Mesh::Mesh(
        const std::vector<Vertex>& vertices,
        const std::vector<uint32_t>& indices
    ) : vertices(vertices), indices(indices), indexCount(static_cast<GLsizei>(indices.size())) {
        recalculateBounds();
        buildBVH(); // Before ebo upload.

        glGenVertexArrays(1, &vao); // Before vbo.
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ebo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);

        // Change to GL_DYNAMIC if the vertices are modifies a lot.
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);

        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
        glEnableVertexAttribArray(0);

        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
        glEnableVertexAttribArray(1);

        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, textureUV)));
        glEnableVertexAttribArray(2);

        glVertexAttribIPointer(3, 4, GL_INT, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, boneIndices)));
        glEnableVertexAttribArray(3);

        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, boneWeights)));
        glEnableVertexAttribArray(4);

        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);
    }

    Mesh::~Mesh(){
        glDeleteVertexArrays(1, &vao);
        glDeleteBuffers(1, &vbo);
        glDeleteBuffers(1, &ebo);
    }

    Mesh::Mesh(Mesh&& other) noexcept : 
        vertices(std::move(other.vertices)),
        indices(std::move(other.indices)),
        nodes(std::move(other.nodes)),
        indexCount(other.indexCount),
        vao(other.vao),
        vbo(other.vbo),
        ebo(other.ebo),
        boundMin(other.boundMin),
        boundMax(other.boundMax)
    {
        other.indexCount = 0;
        other.vao = 0;
        other.vbo = 0;
        other.ebo = 0;
    }

    Mesh& Mesh::operator=(Mesh&& other) noexcept{
        if(this != &other){
            glDeleteVertexArrays(1, &vao);
            glDeleteBuffers(1, &vbo);
            glDeleteBuffers(1, &ebo);

            vertices = std::move(other.vertices);
            indices = std::move(other.indices);
            nodes = std::move(other.nodes);
            boundMin = other.boundMin;
            boundMax = other.boundMax;
            indexCount = other.indexCount;
            vao = other.vao;
            vbo = other.vbo;
            ebo = other.ebo;

            other.indexCount = 0;
            other.vao = 0;
            other.vbo = 0;
            other.ebo = 0;
        }
        return *this;
    }

    void Mesh::bind() const{
        glBindVertexArray(vao);
    }

    void Mesh::recalculateBounds(){
        if(vertices.empty()){
            boundMin = vec3(0.0f);
            boundMax = vec3(0.0f);
            return;
        }

        vec3 bMin(std::numeric_limits<float>::max());
        vec3 bMax(std::numeric_limits<float>::lowest());

        for(size_t i = 0; i < vertices.size(); i++){
            bMin = min(bMin, vertices[i].position);
            bMax = max(bMax, vertices[i].position);
        }

        boundMin = bMin;
        boundMax = bMax;
    }

    void Mesh::buildBVH(){
        nodes.clear();

        uint32_t triCount = static_cast<uint32_t>(indices.size() / 3);
        if(triCount == 0){
            return;
        }

        std::vector<TriData> tris(triCount);
        for(uint32_t i = 0; i < triCount; i++){
            TriData& tri = tris[i];
            tri.i0 = indices[i * 3];
            tri.i1 = indices[i * 3 + 1];
            tri.i2 = indices[i * 3 + 2];

            if(tri.i0 >= vertices.size() || tri.i1 >= vertices.size() || tri.i2 >= vertices.size()){
                return;
            }

            vec3 p0 = vertices[tri.i0].position;
            vec3 p1 = vertices[tri.i1].position;
            vec3 p2 = vertices[tri.i2].position;

            tri.boundMin = min(p0, min(p1, p2));
            tri.boundMax = max(p0, max(p1, p2));
            tri.cent = (p0 + p1 + p2) / 3.0f;
        }

        nodes.resize(2 * triCount);
        std::atomic<uint32_t> nextNode(1);
        buildBVHNode(nodes, tris, nextNode, 0, 0, triCount, 0);
        nodes.resize(nextNode.load());

        for(uint32_t i = 0; i < triCount; i++){
            indices[i * 3] = tris[i].i0;
            indices[i * 3 + 1] = tris[i].i1;
            indices[i * 3 + 2] = tris[i].i2;
        }
    }
}