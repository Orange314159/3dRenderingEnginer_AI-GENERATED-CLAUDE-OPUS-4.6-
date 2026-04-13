#pragma once

// ============================================================
//  userInput.hpp — Input handling & mode switching
// ============================================================

#include <GLFW/glfw3.h>
#include "camera.hpp"
#include "main.hpp"

// Set up GLFW key/mouse callbacks
void initInputCallbacks(GLFWwindow* window);

// Poll and apply input each frame
void processInput(GLFWwindow* window, Camera& camera,
                  RenderMode& mode, bool& wireframe,
                  int& assetIndex, bool& assetReloadRequested,
                  float dt);

// Mouse state (exposed for callbacks)
struct MouseState {
    double lastX    = 0.0;
    double lastY    = 0.0;
    bool   firstMove = true;
    bool   captured  = true;
};

MouseState& getMouseState();
