// ============================================================
//  graphics.cpp — "Double Pipeline" controller
// ============================================================

#include "graphics.hpp"
#include "meshLoader.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <glm/gtc/type_ptr.hpp>
#include <cstring>

// ---- Helpers ----

static std::string readFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "[graphics] Failed to open file: " << path << "\n";
        return "";
    }
    std::stringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

static GLuint compileShader(GLenum type, const std::string& source) {
    GLuint shader = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    int success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char log[512];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::cerr << "[graphics] Shader compile error:\n" << log << "\n";
    }
    return shader;
}

// ---- Shader loading ----

// Loads a combined .glsl file that uses #ifdef VERTEX_SHADER / FRAGMENT_SHADER
// The file must start with #version on the first line.
GLuint loadShaderFromSource(const std::string& filepath,
                            const std::string& /*unused*/) {
    std::string raw = readFile(filepath);
    if (raw.empty()) return 0;

    // #version MUST be the first statement in GLSL.
    // Find the end of the #version line and inject our #define after it.
    size_t firstNewline = raw.find('\n');
    if (firstNewline == std::string::npos) {
        std::cerr << "[graphics] Shader file has no newlines: " << filepath << "\n";
        return 0;
    }

    std::string versionLine = raw.substr(0, firstNewline + 1); // "#version 330 core\n"
    std::string restOfFile  = raw.substr(firstNewline + 1);

    std::string vertSrc = versionLine + "#define VERTEX_SHADER\n"   + restOfFile;
    std::string fragSrc = versionLine + "#define FRAGMENT_SHADER\n" + restOfFile;

    GLuint vert = compileShader(GL_VERTEX_SHADER, vertSrc);
    GLuint frag = compileShader(GL_FRAGMENT_SHADER, fragSrc);

    GLuint program = glCreateProgram();
    glAttachShader(program, vert);
    glAttachShader(program, frag);
    glLinkProgram(program);

    int success;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char log[512];
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << "[graphics] Shader link error:\n" << log << "\n";
    }

    glDeleteShader(vert);
    glDeleteShader(frag);
    return program;
}

GLuint loadShaderProgram(const std::string& filepath) {
    return loadShaderFromSource(filepath, "");
}

// ---- OpenGL init ----

GLFWwindow* initOpenGL(int width, int height, const char* title) {
    if (!glfwInit()) {
        std::cerr << "[graphics] GLFW init failed\n";
        return nullptr;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (!window) {
        std::cerr << "[graphics] Window creation failed\n";
        glfwTerminate();
        return nullptr;
    }
    glfwMakeContextCurrent(window);

    // VSync
    glfwSwapInterval(1);

    GLenum err = glewInit();
    if (err != GLEW_OK) {
        std::cerr << "[graphics] GLEW init failed: " << glewGetErrorString(err) << "\n";
        return nullptr;
    }

    glEnable(GL_DEPTH_TEST);

    std::cout << "[graphics] OpenGL " << glGetString(GL_VERSION)
              << " | Renderer: " << glGetString(GL_RENDERER) << "\n";

    return window;
}

// ---- Raster render ----

void renderRaster(GLuint shaderProgram,
                  GLuint VAO,
                  int    vertexCount,
                  const glm::mat4& model,
                  const glm::mat4& view,
                  const glm::mat4& projection,
                  const glm::vec3& lightPos,
                  const glm::vec3& viewPos) {
    glUseProgram(shaderProgram);

    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "model"),
                       1, GL_FALSE, glm::value_ptr(model));
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "view"),
                       1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "projection"),
                       1, GL_FALSE, glm::value_ptr(projection));

    glUniform3fv(glGetUniformLocation(shaderProgram, "lightPos"),    1, glm::value_ptr(lightPos));
    glUniform3fv(glGetUniformLocation(shaderProgram, "lightColor"),  1, glm::value_ptr(glm::vec3(1.0f)));
    glUniform3fv(glGetUniformLocation(shaderProgram, "viewPos"),     1, glm::value_ptr(viewPos));
    glUniform3fv(glGetUniformLocation(shaderProgram, "objectColor"), 1, glm::value_ptr(glm::vec3(0.6f, 0.75f, 0.9f)));

    glBindVertexArray(VAO);
    glDrawArrays(GL_TRIANGLES, 0, vertexCount);
    glBindVertexArray(0);
}

// ---- Raytrace pipeline ----

RaytraceResources initRaytracePipeline(const std::string& shaderPath, int width, int height) {
    RaytraceResources res;
    res.shaderProgram = loadShaderProgram(shaderPath);

    // Full-screen quad  (-1..1)
    float quadVerts[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
        -1.0f,  1.0f,
         1.0f, -1.0f,
         1.0f,  1.0f,
        -1.0f,  1.0f,
    };

    glGenVertexArrays(1, &res.quadVAO);
    glGenBuffers(1, &res.quadVBO);
    glBindVertexArray(res.quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, res.quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    // Create accumulation texture (RGBA32F)
    glGenTextures(1, &res.accumTexture);
    glBindTexture(GL_TEXTURE_2D, res.accumTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    // Create SSBOs
    glGenBuffers(1, &res.triSSBO);
    glGenBuffers(1, &res.bvhSSBO);

    return res;
}

void updateRaytraceMesh(RaytraceResources& res, const Mesh& mesh) {
    if (mesh.vertexCount == 0 || mesh.bvhNodes.empty()) return;

    res.triCount = mesh.vertexCount / 3;
    res.bvhNodeCount = (int)mesh.bvhNodes.size();

    // 1. Pack Triangles (Pos + Norm + Meta, 7 vec4s per triangle)
    // Layout per triangle: [v0.pos, v0.norm, v1.pos, v1.norm, v2.pos, v2.norm, triMeta]
    // triMeta.x = materialID
    std::vector<glm::vec4> triBuffer;
    triBuffer.reserve(res.triCount * 7);

    auto intAsFloat = [](int v) -> float {
        float f; std::memcpy(&f, &v, sizeof(f)); return f;
    };

    for (int triIdx : mesh.bvhTriOrder) {
        // Vertices
        for (int v = 0; v < 3; v++) {
            const Vertex& vert = mesh.vertices[triIdx * 3 + v];
            triBuffer.push_back(glm::vec4(vert.position, 0.0f));
            triBuffer.push_back(glm::vec4(vert.normal,   0.0f));
        }
        // Triangle Metadata
        int matID = mesh.triangleMaterialIDs[triIdx];
        triBuffer.push_back(glm::vec4(intAsFloat(matID), 0.0f, 0.0f, 0.0f));
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, res.triSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER, triBuffer.size() * sizeof(glm::vec4), triBuffer.data(), GL_STATIC_DRAW);

    // 2. Pack BVH Nodes
    // Shader expects 3 vec4s per node
    std::vector<glm::vec4> bvhBuffer;
    bvhBuffer.reserve(res.bvhNodeCount * 3);

    for (const auto& node : mesh.bvhNodes) {
        // [0] = min.xyz, left
        bvhBuffer.push_back(glm::vec4(node.bounds.min, intAsFloat(node.left)));
        // [1] = max.xyz, right
        bvhBuffer.push_back(glm::vec4(node.bounds.max, intAsFloat(node.right)));
        // [2] = triStart, triCount, 0, 0
        bvhBuffer.push_back(glm::vec4(intAsFloat(node.triStart),
                                      intAsFloat(node.triCount),
                                      0.0f, 0.0f));
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, res.bvhSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER, bvhBuffer.size() * sizeof(glm::vec4), bvhBuffer.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    std::cout << "[graphics] Path tracer mesh updated: " << res.triCount << " tris, " << res.bvhNodeCount << " nodes\n";
}

void handleRaytraceResize(RaytraceResources& res, int width, int height) {
    if (res.accumTexture) glDeleteTextures(1, &res.accumTexture);
    glGenTextures(1, &res.accumTexture);
    glBindTexture(GL_TEXTURE_2D, res.accumTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void renderRaytrace(const RaytraceResources& res,
                    const glm::mat4& view,
                    const glm::mat4& projection,
                    const glm::mat4& meshModel,
                    int   frameCount,
                    float time,
                    int   width,
                    int   height) {
    glUseProgram(res.shaderProgram);

    // Bind SSBOs
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, res.triSSBO);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, res.bvhSSBO);

    // Bind accumulation texture as image
    glBindImageTexture(0, res.accumTexture, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);

    glm::mat4 invView  = glm::inverse(view);
    glm::mat4 invProj  = glm::inverse(projection);
    glm::mat4 invModel = glm::inverse(meshModel);

    glUniform2f(glGetUniformLocation(res.shaderProgram, "resolution"), (float)width, (float)height);
    glUniform1f(glGetUniformLocation(res.shaderProgram, "time"), time);
    glUniform1i(glGetUniformLocation(res.shaderProgram, "frameCount"), frameCount);
    glUniform1i(glGetUniformLocation(res.shaderProgram, "triCount"), res.triCount);
    glUniform1i(glGetUniformLocation(res.shaderProgram, "bvhNodeCount"), res.bvhNodeCount);

    glUniformMatrix4fv(glGetUniformLocation(res.shaderProgram, "invView"), 1, GL_FALSE, glm::value_ptr(invView));
    glUniformMatrix4fv(glGetUniformLocation(res.shaderProgram, "invProjection"), 1, GL_FALSE, glm::value_ptr(invProj));
    glUniformMatrix4fv(glGetUniformLocation(res.shaderProgram, "meshModel"), 1, GL_FALSE, glm::value_ptr(meshModel));
    glUniformMatrix4fv(glGetUniformLocation(res.shaderProgram, "inverseMeshModel"), 1, GL_FALSE, glm::value_ptr(invModel));

    glBindVertexArray(res.quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

// ---- Cornell Box (Raster Sync) ----

BoxResources initBox() {
    BoxResources res;
    // Simple 1x1 quad for walls (we'll scale and rotate it)
    float quad[] = {
        -0.5f, -0.5f, 0.0f,  0.0f, 0.0f, 1.0f,
         0.5f, -0.5f, 0.0f,  0.0f, 0.0f, 1.0f,
        -0.5f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f,
         0.5f, -0.5f, 0.0f,  0.0f, 0.0f, 1.0f,
         0.5f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f,
        -0.5f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f,
    };
    res.vertexCount = 6;
    glGenVertexArrays(1, &res.VAO);
    glGenBuffers(1, &res.VBO);
    glBindVertexArray(res.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, res.VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    return res;
}

static void drawPlane(GLuint sp, GLuint vao, glm::mat4 model, glm::vec3 color) {
    glUniformMatrix4fv(glGetUniformLocation(sp, "model"), 1, GL_FALSE, glm::value_ptr(model));
    glUniform3fv(glGetUniformLocation(sp, "objectColor"), 1, glm::value_ptr(color));
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void renderBox(const BoxResources& box, GLuint sp, const glm::mat4& view, const glm::mat4& proj) {
    glUseProgram(sp);
    glUniformMatrix4fv(glGetUniformLocation(sp, "view"), 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(sp, "projection"), 1, GL_FALSE, glm::value_ptr(proj));
    glUniform3fv(glGetUniformLocation(sp, "lightPos"), 1, glm::value_ptr(glm::vec3(0.0f, 2.4f, -2.0f))); // match raytracer light
    glUniform3fv(glGetUniformLocation(sp, "lightColor"), 1, glm::value_ptr(glm::vec3(1.0f)));

    // Floor (Y = -1.5)
    drawPlane(sp, box.VAO, glm::translate(glm::mat4(1.0f), glm::vec3(0,-1.5, 0)) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1,0,0)) * glm::scale(glm::mat4(1.0f), glm::vec3(5, 10, 1)), glm::vec3(0.8));
    // Ceiling (Y = 2.5)
    drawPlane(sp, box.VAO, glm::translate(glm::mat4(1.0f), glm::vec3(0, 2.5, 0)) * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1,0,0)) * glm::scale(glm::mat4(1.0f), glm::vec3(5, 10, 1)), glm::vec3(0.8));
    // Left (Red, X = -2.5)
    drawPlane(sp, box.VAO, glm::translate(glm::mat4(1.0f), glm::vec3(-2.5, 0.5, 0)) * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0,1,0)) * glm::scale(glm::mat4(1.0f), glm::vec3(10, 4, 1)), glm::vec3(0.7, 0.1, 0.1));
    // Right (Green, X = 2.5)
    drawPlane(sp, box.VAO, glm::translate(glm::mat4(1.0f), glm::vec3(2.5, 0.5, 0)) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0,1,0)) * glm::scale(glm::mat4(1.0f), glm::vec3(10, 4, 1)), glm::vec3(0.1, 0.7, 0.1));
    // Back (Z = -5.0)
    drawPlane(sp, box.VAO, glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.5, -5)) * glm::scale(glm::mat4(1.0f), glm::vec3(5, 4, 1)), glm::vec3(0.8));
}

// ---- Skybox ----

SkyboxResources initSkybox(const std::string& shaderPath) {
    SkyboxResources sky;
    sky.shaderProgram = loadShaderProgram(shaderPath);

    // Same full-screen quad as raytrace
    float quadVerts[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
        -1.0f,  1.0f,
         1.0f, -1.0f,
         1.0f,  1.0f,
        -1.0f,  1.0f,
    };

    glGenVertexArrays(1, &sky.quadVAO);
    glGenBuffers(1, &sky.quadVBO);
    glBindVertexArray(sky.quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, sky.quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);

    return sky;
}

void renderSkybox(const SkyboxResources& sky,
                  const glm::mat4& view,
                  const glm::mat4& projection,
                  float time) {
    // Draw sky behind everything: write depth but allow objects in front
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);  // don't write to depth buffer

    glUseProgram(sky.shaderProgram);

    glm::mat4 invView = glm::inverse(view);
    glm::mat4 invProj = glm::inverse(projection);

    glUniformMatrix4fv(glGetUniformLocation(sky.shaderProgram, "invView"),
                       1, GL_FALSE, glm::value_ptr(invView));
    glUniformMatrix4fv(glGetUniformLocation(sky.shaderProgram, "invProjection"),
                       1, GL_FALSE, glm::value_ptr(invProj));
    glUniform1f(glGetUniformLocation(sky.shaderProgram, "time"), time);

    glBindVertexArray(sky.quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

// ---- Wireframe ----

void setWireframe(bool enabled) {
    if (enabled)
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    else
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}
