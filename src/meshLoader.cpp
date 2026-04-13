// ============================================================
//  meshLoader.cpp — OBJ loader + BVH construction
// ============================================================

#include "meshLoader.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <numeric>
#include <glm/gtc/type_ptr.hpp>

// ---- AABB methods ----

void AABB::expand(const glm::vec3& point) {
    min = glm::min(min, point);
    max = glm::max(max, point);
}

void AABB::expand(const AABB& other) {
    min = glm::min(min, other.min);
    max = glm::max(max, other.max);
}

glm::vec3 AABB::center() const {
    return (min + max) * 0.5f;
}

// ---- OBJ Loader ----

Mesh loadOBJ(const std::string& filepath) {
    Mesh mesh;

    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[meshLoader] Failed to open: " << filepath << "\n";
        return mesh;
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> texCoords;
    int currentMat = 0;

    std::string line;
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::string prefix;
        iss >> prefix;

        if (prefix == "v") {
            glm::vec3 p;
            iss >> p.x >> p.y >> p.z;
            positions.push_back(p);
        } else if (prefix == "vn") {
            glm::vec3 n;
            iss >> n.x >> n.y >> n.z;
            normals.push_back(n);
        } else if (prefix == "vt") {
            glm::vec2 t;
            iss >> t.x >> t.y;
            texCoords.push_back(t);
        } else if (prefix == "g" || prefix == "o") {
            std::string name;
            iss >> name;
            if (name.find("Glass") != std::string::npos)    currentMat = 1;
            else if (name.find("Mirror") != std::string::npos) currentMat = 2;
            else if (name.find("Emissive") != std::string::npos) currentMat = 3;
            else currentMat = 0;
        } else if (prefix == "f") {
            // Parse face — supports v, v/vt, v/vt/vn, v//vn
            std::string token;
            std::vector<Vertex> faceVerts;
            while (iss >> token) {
                Vertex vert{};
                int vi = 0, ti = 0, ni = 0;

                // Detect format by looking for slashes
                size_t s1 = token.find('/');
                if (s1 == std::string::npos) {
                    // Format: v
                    vi = std::stoi(token);
                } else {
                    vi = std::stoi(token.substr(0, s1));
                    size_t s2 = token.find('/', s1 + 1);
                    if (s2 == std::string::npos) {
                        // Format: v/vt
                        ti = std::stoi(token.substr(s1 + 1));
                    } else if (s2 == s1 + 1) {
                        // Format: v//vn
                        ni = std::stoi(token.substr(s2 + 1));
                    } else {
                        // Format: v/vt/vn
                        ti = std::stoi(token.substr(s1 + 1, s2 - s1 - 1));
                        ni = std::stoi(token.substr(s2 + 1));
                    }
                }

                if (vi > 0) vert.position = positions[vi - 1];
                if (ti > 0 && ti <= (int)texCoords.size())
                    vert.texCoord = texCoords[ti - 1];
                if (ni > 0 && ni <= (int)normals.size())
                    vert.normal = normals[ni - 1];

                faceVerts.push_back(vert);
            }
            // Triangulate (fan)
            for (size_t i = 1; i + 1 < faceVerts.size(); ++i) {
                mesh.vertices.push_back(faceVerts[0]);
                mesh.vertices.push_back(faceVerts[i]);
                mesh.vertices.push_back(faceVerts[i + 1]);
                mesh.triangleMaterialIDs.push_back(currentMat);
            }
        }
    }

    mesh.vertexCount = (int)mesh.vertices.size();

    // If no normals were in the file, compute flat normals
    bool hasNormals = !normals.empty();
    if (!hasNormals) {
        for (size_t i = 0; i + 2 < mesh.vertices.size(); i += 3) {
            glm::vec3 e1 = mesh.vertices[i + 1].position - mesh.vertices[i].position;
            glm::vec3 e2 = mesh.vertices[i + 2].position - mesh.vertices[i].position;
            glm::vec3 n  = glm::normalize(glm::cross(e1, e2));
            mesh.vertices[i].normal     = n;
            mesh.vertices[i + 1].normal = n;
            mesh.vertices[i + 2].normal = n;
        }
    }

    std::cout << "[meshLoader] Loaded " << filepath
              << " — " << mesh.vertexCount / 3 << " triangles\n";
    return mesh;
}

// ---- Mesh processing ----

void normalizeMesh(Mesh& mesh) {
    if (mesh.vertices.empty()) return;

    // 1. Find AABB
    AABB bounds;
    for (const auto& v : mesh.vertices) {
        bounds.expand(v.position);
    }

    glm::vec3 center = (bounds.min + bounds.max) * 0.5f;
    glm::vec3 size   = bounds.max - bounds.min;
    float maxDim = std::max({size.x, size.y, size.z});

    if (maxDim < 0.0001f) return;

    // 2. Center and Scale
    // We want the mesh to fit within a ~2.0 unit box (to match Cornell Box)
    float scale = 2.0f / maxDim;

    for (auto& v : mesh.vertices) {
        v.position = (v.position - center) * scale;
    }

    std::cout << "[meshLoader] Normalized " << mesh.vertexCount / 3 
              << " tris. Original max dimension: " << maxDim << "\n";
}

// ---- GPU upload ----

void uploadMeshToGPU(Mesh& mesh) {
    glGenVertexArrays(1, &mesh.VAO);
    glGenBuffers(1, &mesh.VBO);

    glBindVertexArray(mesh.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.VBO);
    glBufferData(GL_ARRAY_BUFFER,
                 mesh.vertices.size() * sizeof(Vertex),
                 mesh.vertices.data(), GL_STATIC_DRAW);

    // position
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          (void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(0);
    // normal
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(1);
    // texcoord
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          (void*)offsetof(Vertex, texCoord));
    glEnableVertexAttribArray(2);

    glBindVertexArray(0);
}

// ---- BVH construction (SAH-based) ----

static void buildBVHRecursive(Mesh& mesh,
                               std::vector<int>& triIndices,
                               int nodeIdx, int start, int count) {
    // NOTE: Do NOT hold a reference to mesh.bvhNodes[nodeIdx] across
    // emplace_back calls — vector reallocation invalidates references.

    // Compute bounds for this set of triangles
    AABB bounds;
    for (int i = start; i < start + count; ++i) {
        int tri = triIndices[i];
        for (int v = 0; v < 3; ++v) {
            bounds.expand(mesh.vertices[tri * 3 + v].position);
        }
    }
    mesh.bvhNodes[nodeIdx].bounds = bounds;

    // Leaf
    if (count <= 4) {
        mesh.bvhNodes[nodeIdx].triStart = start;
        mesh.bvhNodes[nodeIdx].triCount = count;
        return;
    }

    // Split on longest axis
    glm::vec3 extent = bounds.max - bounds.min;
    int axis = 0;
    if (extent.y > extent.x) axis = 1;
    if (extent.z > extent[axis]) axis = 2;

    float mid = bounds.center()[axis];

    // Partition
    int splitIdx = start;
    for (int i = start; i < start + count; ++i) {
        glm::vec3 centroid(0.0f);
        for (int v = 0; v < 3; ++v)
            centroid += mesh.vertices[triIndices[i] * 3 + v].position;
        centroid /= 3.0f;

        if (centroid[axis] < mid) {
            std::swap(triIndices[i], triIndices[splitIdx]);
            splitIdx++;
        }
    }

    // Prevent degenerate splits
    if (splitIdx == start || splitIdx == start + count) {
        splitIdx = start + count / 2;
    }

    int leftCount  = splitIdx - start;
    int rightCount = count - leftCount;

    // Allocate child nodes (may reallocate the vector!)
    int leftIdx  = (int)mesh.bvhNodes.size();
    mesh.bvhNodes.emplace_back();
    int rightIdx = (int)mesh.bvhNodes.size();
    mesh.bvhNodes.emplace_back();

    // Safe: index-based access after reallocation
    mesh.bvhNodes[nodeIdx].left  = leftIdx;
    mesh.bvhNodes[nodeIdx].right = rightIdx;

    buildBVHRecursive(mesh, triIndices, leftIdx,  start,    leftCount);
    buildBVHRecursive(mesh, triIndices, rightIdx, splitIdx, rightCount);
}

void buildBVH(Mesh& mesh) {
    int triCount = mesh.vertexCount / 3;
    if (triCount == 0) return;

    std::vector<int> triIndices(triCount);
    std::iota(triIndices.begin(), triIndices.end(), 0);

    mesh.bvhNodes.clear();
    mesh.bvhNodes.emplace_back(); // root = index 0

    buildBVHRecursive(mesh, triIndices, 0, 0, triCount);

    // Save the reordered triangle indices for GPU raytracing
    mesh.bvhTriOrder = triIndices;

    std::cout << "[meshLoader] BVH built — " << mesh.bvhNodes.size() << " nodes\n";
}

// ---- BVH debug wireframe lines ----

static void addAABBLines(std::vector<glm::vec3>& lines, const AABB& b) {
    glm::vec3 corners[8] = {
        {b.min.x, b.min.y, b.min.z}, {b.max.x, b.min.y, b.min.z},
        {b.max.x, b.max.y, b.min.z}, {b.min.x, b.max.y, b.min.z},
        {b.min.x, b.min.y, b.max.z}, {b.max.x, b.min.y, b.max.z},
        {b.max.x, b.max.y, b.max.z}, {b.min.x, b.max.y, b.max.z}
    };
    // 12 edges
    int edges[24] = {
        0,1, 1,2, 2,3, 3,0,   // front
        4,5, 5,6, 6,7, 7,4,   // back
        0,4, 1,5, 2,6, 3,7    // sides
    };
    for (int i = 0; i < 24; i += 2) {
        lines.push_back(corners[edges[i]]);
        lines.push_back(corners[edges[i + 1]]);
    }
}

void buildBVHDebugLines(Mesh& mesh) {
    std::vector<glm::vec3> lines;
    for (const auto& node : mesh.bvhNodes) {
        addAABBLines(lines, node.bounds);
    }

    mesh.bvhLineVertexCount = (int)lines.size();

    glGenVertexArrays(1, &mesh.bvhVAO);
    glGenBuffers(1, &mesh.bvhVBO);
    glBindVertexArray(mesh.bvhVAO);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.bvhVBO);
    glBufferData(GL_ARRAY_BUFFER,
                 lines.size() * sizeof(glm::vec3),
                 lines.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

void drawBVHDebug(const Mesh& mesh, GLuint shaderProgram,
                  const glm::mat4& model,
                  const glm::mat4& view,
                  const glm::mat4& projection) {
    if (mesh.bvhLineVertexCount == 0) return;

    glUseProgram(shaderProgram);
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "model"),
                       1, GL_FALSE, glm::value_ptr(model));
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "view"),
                       1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "projection"),
                       1, GL_FALSE, glm::value_ptr(projection));

    // Draw BVH boxes in green wireframe
    glUniform3f(glGetUniformLocation(shaderProgram, "objectColor"), 0.0f, 1.0f, 0.3f);

    glBindVertexArray(mesh.bvhVAO);
    glDrawArrays(GL_LINES, 0, mesh.bvhLineVertexCount);
    glBindVertexArray(0);
}
