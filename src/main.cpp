#include <iostream>
#include <vector>
#include <string>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "graphics.hpp"
#include "meshLoader.hpp"
#include "userInput.hpp"
#include "camera.hpp"
#include "main.hpp"

int main() {
    // ---- Init window + OpenGL ----
    GLFWwindow* window = initOpenGL(WINDOW_WIDTH, WINDOW_HEIGHT, WINDOW_TITLE);
    if (!window) return -1;

    // ---- Load shaders ----
    GLuint rasterShader = loadShaderProgram("shaders/shader.glsl");
    RaytraceResources raytrace = initRaytracePipeline("shaders/raycast.glsl", WINDOW_WIDTH, WINDOW_HEIGHT);
    SkyboxResources skybox = initSkybox("shaders/skybox.glsl");
    BoxResources cornellBox = initBox();

    if (!rasterShader) {
        std::cerr << "[main] Failed to load raster shader\n";
        return -1;
    }

    // ---- Assets & Scenes ----
    std::vector<std::string> assetPaths = {
        "assets/model.obj",
        "assets/prism_mirror.obj",
        "assets/lights.obj",
        "assets/hall_mirrors.obj"
    };
    int  assetIndex = 0;
    bool assetReloadRequested = false;

    std::string modelPath = assetPaths[assetIndex];
    std::cout << "[main] Initial scene: " << modelPath << "\n";
    
    Mesh mesh = loadOBJ(modelPath);
    if (mesh.vertexCount > 0) {
        normalizeMesh(mesh);
        uploadMeshToGPU(mesh);
        buildBVH(mesh);
        updateRaytraceMesh(raytrace, mesh);
    } else {
        std::cerr << "[main] Critical: Could not load " << modelPath << "\n";
    }

    // ---- Camera & State ----
    Camera camera;
    // Set vantage point looking into the Cornell Box
    camera.position = glm::vec3(0.0f, 0.5f, 4.8f);

    RenderMode renderMode = RenderMode::Raster;
    bool       wireframe  = false;

    // Path tracing accumulation
    int       frameCount = 0;
    glm::mat4 prevView   = camera.getViewMatrix();
    RenderMode prevMode  = renderMode;

    initInputCallbacks(window);

    // Delta time
    float lastFrame = 0.0f;

    // ---- Main loop ----
    while (!glfwWindowShouldClose(window)) {
        float currentFrame = (float)glfwGetTime();
        float dt           = currentFrame - lastFrame;
        lastFrame          = currentFrame;

        glfwPollEvents();
        processInput(window, camera, renderMode, wireframe, assetIndex, assetReloadRequested, dt);

        if (assetReloadRequested) {
            assetReloadRequested = false;
            // Wrap index
            if (assetIndex < 0) assetIndex = (int)assetPaths.size() - 1;
            if (assetIndex >= (int)assetPaths.size()) assetIndex = 0;

            std::string path = assetPaths[assetIndex];
            std::cout << "[main] Reloading asset: " << path << "\n";
            
            // Clean up old GPU buffers if necessary (existing Mesh doesn't have a destructor)
            // For now, we'll just reload. Continuous reloading might leak GL buffers, 
            // but for few swaps it's fine.
            mesh = loadOBJ(path);
            if (mesh.vertexCount > 0) {
                normalizeMesh(mesh);
                uploadMeshToGPU(mesh);
                buildBVH(mesh);
                updateRaytraceMesh(raytrace, mesh);
                frameCount = 0; // Reset accumulation
            }
        }

        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        
        // Handle window resizing
        static int lastW = fbW, lastH = fbH;
        if (fbW != lastW || fbH != lastH) {
            handleRaytraceResize(raytrace, fbW, fbH);
            frameCount = 0;
            lastW = fbW; lastH = fbH;
        }

        // Reset accumulation if camera moves or mode changes
        glm::mat4 currView = camera.getViewMatrix();
        if (currView != prevView || renderMode != prevMode) {
            frameCount = 0;
            prevView = currView;
            prevMode = renderMode;
        } else {
            frameCount++;
        }

        // ---- Render ----
        glViewport(0, 0, fbW, fbH);
        glClearColor(0.01f, 0.01f, 0.01f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 view = camera.getViewMatrix();
        glm::mat4 proj = glm::perspective(glm::radians(60.0f), (float)fbW/(float)fbH, 0.1f, 1000.0f);

        // Shared mesh transform (used by both pipelines)
        glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(-0.8f, -0.6f, -2.0f));
        glm::vec3 lightPos(0.0f, 2.4f, -2.0f);

        if (renderMode == RenderMode::Raster) {
            // Draw Cornell Box walls
            renderBox(cornellBox, rasterShader, view, proj);

            setWireframe(wireframe);

            if (mesh.vertexCount > 0) {
                renderRaster(rasterShader, mesh.VAO, mesh.vertexCount, model, view, proj, lightPos, camera.position);
            }
            setWireframe(false);
        } else {
            // Path trace mode
            glDisable(GL_DEPTH_TEST);
            renderRaytrace(raytrace, view, proj, model, frameCount, currentFrame, fbW, fbH);
            glEnable(GL_DEPTH_TEST);
        }

        glfwSwapBuffers(window);
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
