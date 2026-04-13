// ============================================================
//  userInput.cpp — GLFW input handling
// ============================================================

#include "userInput.hpp"
#include <iostream>

static MouseState g_mouse;
MouseState& getMouseState() { return g_mouse; }

// Accumulated mouse deltas between frames (written by callback, read by processInput)
static double g_dx = 0.0;
static double g_dy = 0.0;

// ---- GLFW callbacks ----

static void cursorCallback(GLFWwindow* /*window*/, double xpos, double ypos) {
    auto& ms = getMouseState();
    if (ms.firstMove) {
        ms.lastX     = xpos;
        ms.lastY     = ypos;
        ms.firstMove = false;
        return;
    }

    // Accumulate deltas — multiple callback fires per frame get summed
    g_dx += xpos - ms.lastX;
    g_dy += ypos - ms.lastY;

    ms.lastX = xpos;
    ms.lastY = ypos;
}

static void keyCallback(GLFWwindow* window, int key, int /*scancode*/,
                         int action, int /*mods*/) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        auto& ms = getMouseState();
        ms.captured = !ms.captured;
        glfwSetInputMode(window, GLFW_CURSOR,
                         ms.captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        ms.firstMove = true;
        // Reset deltas so the camera doesn't jump on re-capture
        g_dx = 0.0;
        g_dy = 0.0;
    }
}

void initInputCallbacks(GLFWwindow* window) {
    glfwSetCursorPosCallback(window, cursorCallback);
    glfwSetKeyCallback(window, keyCallback);

    // Start with captured cursor
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
}

// ---- Per-frame processing ----

void processInput(GLFWwindow* window, Camera& camera,
                  RenderMode& mode, bool& wireframe,
                  int& assetIndex, bool& assetReloadRequested,
                  float dt) {
    // Close on Ctrl+Q
    if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS &&
        glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, true);
    }

    // ---- Movement ----
    int fwd = 0, rgt = 0, upw = 0;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) fwd += 1;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) fwd -= 1;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) rgt += 1;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) rgt -= 1;
    if (glfwGetKey(window, GLFW_KEY_SPACE)      == GLFW_PRESS) upw += 1;
    if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT)  == GLFW_PRESS) upw -= 1;
    camera.processKeyboard(fwd, rgt, upw, dt);

    // ---- Roll ----
    if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS &&
        glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) != GLFW_PRESS)
        camera.processRoll(-1.0f, dt);
    if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS)
        camera.processRoll(1.0f, dt);

    // ---- Mouse look ----
    auto& ms = getMouseState();
    if (ms.captured && !ms.firstMove) {
        // Consume accumulated deltas from the cursor callback
        float dx = (float)g_dx;
        float dy = (float)g_dy;
        g_dx = 0.0;
        g_dy = 0.0;

        if (dx != 0.0f || dy != 0.0f) {
            camera.processMouseLook(dx, dy);
        }
    }

    // ---- Toggle render mode (Tab) ----
    static bool tabWasPressed = false;
    if (glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS) {
        if (!tabWasPressed) {
            mode = (mode == RenderMode::Raster) ? RenderMode::Raytrace
                                                 : RenderMode::Raster;
            std::cout << "[input] Render mode: "
                      << (mode == RenderMode::Raster ? "Raster" : "Raytrace") << "\n";
        }
        tabWasPressed = true;
    } else {
        tabWasPressed = false;
    }

    // ---- Toggle wireframe (F1) ----
    static bool f1WasPressed = false;
    if (glfwGetKey(window, GLFW_KEY_F1) == GLFW_PRESS) {
        if (!f1WasPressed) {
            wireframe = !wireframe;
            std::cout << "[input] Wireframe: " << (wireframe ? "ON" : "OFF") << "\n";
        }
        f1WasPressed = true;
    } else {
        f1WasPressed = false;
    }

    // ---- Asset Switching ([ and ]) ----
    static bool openBracePressed = false;
    if (glfwGetKey(window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS) {
        if (!openBracePressed) {
            assetIndex--;
            assetReloadRequested = true;
        }
        openBracePressed = true;
    } else {
        openBracePressed = false;
    }

    static bool closeBracePressed = false;
    if (glfwGetKey(window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS) {
        if (!closeBracePressed) {
            assetIndex++;
            assetReloadRequested = true;
        }
        closeBracePressed = true;
    } else {
        closeBracePressed = false;
    }
}
