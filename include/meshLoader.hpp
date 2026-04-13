#pragma once

// ============================================================
//  meshLoader.hpp — OBJ loading + BVH construction
//  Returns a Mesh with vertex data AND a BVH tree for
//  visualization / raycasting.
// ============================================================

#include <glm/glm.hpp>
#include <GL/glew.h>
#include <vector>
#include <string>

// ----- Vertex layout -----
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 texCoord;
};

// ----- AABB for BVH -----
struct AABB {
    glm::vec3 min{1e30f};
    glm::vec3 max{-1e30f};

    void expand(const glm::vec3& point);
    void expand(const AABB& other);
    glm::vec3 center() const;
};

// ----- BVH node -----
struct BVHNode {
    AABB bounds;
    int  left      = -1;   // index into BVH node pool, -1 = leaf
    int  right     = -1;
    int  triStart  = -1;   // range in sorted triangle array
    int  triCount  = 0;
};

// ----- Mesh: GPU buffers + BVH -----
struct Mesh {
    // GPU handles
    GLuint VAO = 0, VBO = 0, EBO = 0;
    int    vertexCount = 0;
    int    indexCount  = 0;

    // CPU-side data
    std::vector<Vertex>   vertices;
    std::vector<uint32_t> indices;

    // BVH
    std::vector<BVHNode> bvhNodes;
    std::vector<int>     bvhTriOrder; // triangle indices in BVH traversal order
    std::vector<int>     triangleMaterialIDs; // Material index per triangle (face)

    // Wireframe BVH boxes (for debug visualization)
    GLuint bvhVAO = 0, bvhVBO = 0;
    int    bvhLineVertexCount = 0;
};

// ----- API -----
Mesh loadOBJ(const std::string& filepath);
// Normalize mesh scale and center it at origin
void normalizeMesh(Mesh& mesh);

void uploadMeshToGPU(Mesh& mesh);
void buildBVH(Mesh& mesh);
void buildBVHDebugLines(Mesh& mesh);
void drawBVHDebug(const Mesh& mesh, GLuint shaderProgram,
                  const glm::mat4& model,
                  const glm::mat4& view,
                  const glm::mat4& projection);
