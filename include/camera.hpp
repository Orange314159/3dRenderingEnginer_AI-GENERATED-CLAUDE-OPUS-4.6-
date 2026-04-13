#pragma once

// ============================================================
//  camera.hpp — 6-axis free camera
//  WASD translation + mouse look (pitch/yaw) + Q/E roll
// ============================================================

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

class Camera {
public:
    // State
    glm::vec3 position{0.0f, 0.0f, 5.0f};
    glm::quat orientation{glm::quat(1.0f, 0.0f, 0.0f, 0.0f)}; // identity

    // Tuning knobs
    float moveSpeed     = 5.0f;
    float lookSensitivity = 0.002f;
    float rollSpeed     = 1.5f;   // radians / sec

    // ---- Methods ----
    glm::mat4 getViewMatrix() const;
    glm::vec3 front()  const;
    glm::vec3 right()  const;
    glm::vec3 up()     const;

    // Call each frame
    void processKeyboard(int forward, int rightward, int upward, float dt);
    void processMouseLook(float dx, float dy);
    void processRoll(float direction, float dt);  // direction: -1 or +1
};
