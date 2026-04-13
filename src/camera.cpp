// ============================================================
//  camera.cpp — 6-axis quaternion camera
// ============================================================

#include "camera.hpp"

glm::vec3 Camera::front() const {
    return glm::normalize(orientation * glm::vec3(0.0f, 0.0f, -1.0f));
}

glm::vec3 Camera::right() const {
    return glm::normalize(orientation * glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::vec3 Camera::up() const {
    return glm::normalize(orientation * glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Camera::getViewMatrix() const {
    return glm::lookAt(position, position + front(), up());
}

void Camera::processKeyboard(int forward, int rightward, int upward, float dt) {
    glm::vec3 velocity(0.0f);
    velocity += front()  * (float)forward;
    velocity += right()  * (float)rightward;
    velocity += up()     * (float)upward;

    if (glm::length(velocity) > 0.001f) {
        position += glm::normalize(velocity) * moveSpeed * dt;
    }
}

void Camera::processMouseLook(float dx, float dy) {
    // Yaw around world-up  (keeps "up" intuitive)
    glm::quat yaw   = glm::angleAxis(-dx * lookSensitivity, glm::vec3(0, 1, 0));
    // Pitch around local right axis
    glm::quat pitch = glm::angleAxis(-dy * lookSensitivity, right());

    orientation = glm::normalize(yaw * pitch * orientation);
}

void Camera::processRoll(float direction, float dt) {
    glm::quat roll = glm::angleAxis(direction * rollSpeed * dt, front());
    orientation = glm::normalize(roll * orientation);
}
