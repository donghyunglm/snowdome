#include "HarimModule.h"
#include <GL/glfw3.h>
#include <algorithm>
#include <cmath>

namespace {
bool forwardKey = false, backKey = false, leftKey = false, rightKey = false;

// XZ positions use the same coordinates as the house and tree in main.cpp.
bool collides(glm::vec2 p) {
    const float snowmanRadius = 0.204f;
    const glm::vec2 houseMin(-1.65f, -0.725f), houseMax(0.05f, 0.725f);
    glm::vec2 closest(glm::clamp(p.x, houseMin.x, houseMax.x), glm::clamp(p.y, houseMin.y, houseMax.y));
    glm::vec2 delta = p - closest;
    if (glm::dot(delta, delta) < snowmanRadius * snowmanRadius) return true;
    const glm::vec2 treeCenter(1.55f, -0.5f);
    delta = p - treeCenter;
    const float treeClearance = snowmanRadius + 0.85f;
    return glm::dot(delta, delta) < treeClearance * treeClearance;
}
}
namespace Harim {
void initialize(SceneState&) {}
void update(SceneState& state, float deltaTime) {
    glm::vec3 direction(float(rightKey) - float(leftKey), 0.0f, float(backKey) - float(forwardKey));
    if (state.firstPerson) {
        const glm::vec3 forward(std::cos(state.firstPersonYaw), 0.0f, std::sin(state.firstPersonYaw));
        const glm::vec3 right(-forward.z, 0.0f, forward.x);
        direction = right * direction.x - forward * direction.z;
    }
    const float length = glm::length(direction);
    if (length == 0.0f) return;
    // Position is an offset from the original snowman location.
    glm::vec3 step = direction / length * (2.0f * std::min(std::max(deltaTime, 0.0f), 0.1f));
    glm::vec2 center(state.snowmanPosition.x + 0.35f, state.snowmanPosition.z + 1.55f);
    // Apply each axis separately so diagonal movement can slide along walls.
    glm::vec2 candidate = center + glm::vec2(step.x, 0.0f);
    if (glm::length(candidate) <= 4.0f && !collides(candidate)) center = candidate;
    candidate = center + glm::vec2(0.0f, step.z);
    if (glm::length(candidate) <= 4.0f && !collides(candidate)) center = candidate;
    state.snowmanPosition = glm::vec3(center.x - 0.35f, 0.0f, center.y - 1.55f);
}
void onKey(SceneState&, int key, int action) {
    if (action != GLFW_PRESS && action != GLFW_RELEASE) return;
    const bool down = action == GLFW_PRESS;
    switch (key) {
    case GLFW_KEY_W: forwardKey = down; break;
    case GLFW_KEY_S: backKey = down; break;
    case GLFW_KEY_A: leftKey = down; break;
    case GLFW_KEY_D: rightKey = down; break;
    }
}
void render(const RenderContext&, const SceneState&) {}
void reset(SceneState& state) {
    state.snowmanPosition = glm::vec3(0.0f);
    forwardKey = backKey = leftKey = rightKey = false;
}
}

