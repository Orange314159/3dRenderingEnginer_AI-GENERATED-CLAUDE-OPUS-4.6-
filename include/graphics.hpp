#pragma once

// ============================================================
//  graphics.hpp — "Double Pipeline" controller
//  Manages both the raster (OpenGL) and raytrace render paths.
// ============================================================

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <string>

// ----- Shader helpers -----
GLuint loadShaderProgram(const std::string& filepath);
GLuint loadShaderFromSource(const std::string& filepath,
                            const std::string& define);

// ----- Initialization -----
GLFWwindow* initOpenGL(int width, int height, const char* title);

// ----- Raster pipeline -----
void renderRaster(GLuint shaderProgram,
                  GLuint VAO,
                  int    vertexCount,
                  const glm::mat4& model,
                  const glm::mat4& view,
                  const glm::mat4& projection,
                  const glm::vec3& lightPos,
                  const glm::vec3& viewPos);

// ----- Raytrace pipeline (full-screen quad) -----
struct RaytraceResources {
    GLuint shaderProgram = 0;
    GLuint quadVAO       = 0;
    GLuint quadVBO       = 0;

    // GPU Buffers for the path tracer
    GLuint triSSBO      = 0; // Triangle position data
    GLuint bvhSSBO      = 0; // BVH node data
    GLuint accumTexture = 0; // Progressive accumulation buffer

    // Mesh stats for uniforms
    int triCount     = 0;
    int bvhNodeCount = 0;
};

// Forward declaration of Mesh from meshLoader.hpp
struct Mesh;

RaytraceResources initRaytracePipeline(const std::string& shaderPath, int width, int height);
void updateRaytraceMesh(RaytraceResources& res, const Mesh& mesh);
void handleRaytraceResize(RaytraceResources& res, int width, int height);
void renderRaytrace(const RaytraceResources& res,
                    const glm::mat4& view,
                    const glm::mat4& projection,
                    const glm::mat4& meshModel,
                    int   frameCount,
                    float time,
                    int   width,
                    int   height);

// ----- Cornell Box (Raster sync) -----
struct BoxResources {
    GLuint VAO = 0, VBO = 0;
    int    vertexCount = 0;
};

BoxResources initBox();
void renderBox(const BoxResources& box, GLuint shaderProgram,
               const glm::mat4& view, const glm::mat4& projection);

// ----- Skybox (procedural) -----
struct SkyboxResources {
    GLuint shaderProgram = 0;
    GLuint quadVAO       = 0;
    GLuint quadVBO       = 0;
};

SkyboxResources initSkybox(const std::string& shaderPath);
void renderSkybox(const SkyboxResources& sky,
                  const glm::mat4& view,
                  const glm::mat4& projection,
                  float time);

// ----- Wireframe toggle -----
void setWireframe(bool enabled);

