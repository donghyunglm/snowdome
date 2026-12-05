#include "HarimModule.h"
#include "wonwoo/WonwooModule.h"
#include <GL/glm/gtc/type_ptr.hpp>
#include <vector>
#include <cstddef>
#include <GL/glfw3.h>
#include <algorithm>
#include <cmath>

namespace {
bool forwardKey = false, backKey = false, leftKey = false, rightKey = false;
struct Track { glm::vec2 position; float depth; float createdAt; };
std::vector<Track> tracks;
float distanceSinceTrack = 0.0f;
float elapsedSeconds = 0.0f;
constexpr float TrackSpacing = 0.07f;
constexpr float TrackLifetime = 8.0f;
constexpr float TrackFadeDuration = 4.0f;
void addTrack(glm::vec2 p) {
    tracks.push_back({p, Wonwoo::snowSurfaceDepth(), elapsedSeconds});
}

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
    elapsedSeconds += std::max(deltaTime, 0.0f);
    tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [](const Track& t) {
        return elapsedSeconds - t.createdAt >= TrackLifetime;
    }), tracks.end());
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
    const glm::vec2 previous = center;
    // Apply each axis separately so diagonal movement can slide along walls.
    glm::vec2 candidate = center + glm::vec2(step.x, 0.0f);
    if (glm::length(candidate) <= (state.firstPerson ? 10.8f : 4.0f) && !collides(candidate)) center = candidate;
    candidate = center + glm::vec2(0.0f, step.z);
    if (glm::length(candidate) <= (state.firstPerson ? 10.8f : 4.0f) && !collides(candidate)) center = candidate;
    state.snowmanPosition = glm::vec3(center.x - 0.35f, 0.0f, center.y - 1.55f);
    const glm::vec2 movement = center - previous;
    const float traveled = glm::length(movement);
    if (traveled > 0.00001f) {
        const glm::vec2 dir = movement / traveled;
        float remaining = traveled;
        glm::vec2 position = previous;
        while (distanceSinceTrack + remaining >= TrackSpacing) {
            const float needed = TrackSpacing - distanceSinceTrack;
            position += dir * needed; remaining -= needed;
            addTrack(position); distanceSinceTrack = 0.0f;
        }
        distanceSinceTrack += remaining;
    }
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
float snowTrailAmount(glm::vec2 point) {
    float amount = 0.0f;
    for (const auto& track : tracks) {
        const glm::vec2 d = point - track.position;
        if (std::abs(d.x) > .26f || std::abs(d.y) > .26f) continue;
        const float r = glm::length(d) / .26f;
        if (r >= 1.0f) continue;
        const float shape = 1.0f - r * r;
        const float age = elapsedSeconds - track.createdAt;
        const float fadeStart = TrackLifetime - TrackFadeDuration;
        const float fade = age <= fadeStart ? 1.0f : glm::clamp((TrackLifetime - age) / TrackFadeDuration, 0.0f, 1.0f);
        amount = glm::max(amount, shape * shape * fade);
    }
    return amount;
}
float snowIndentation(glm::vec2 point, float snow) {
    float depth = 0.0f;
    for (const auto& track : tracks) {
        const glm::vec2 d = point - track.position;
        if (std::abs(d.x) > .26f || std::abs(d.y) > .26f) continue;
        const float r = glm::length(d) / .26f;
        if (r >= 1.0f) continue;
        const float shape = (1.0f - r * r);
        const float covered = glm::max(0.0f, snow - track.depth);
        const float age = elapsedSeconds - track.createdAt;
        const float fadeStart = TrackLifetime - TrackFadeDuration;
        const float fade = age <= fadeStart ? 1.0f : glm::clamp((TrackLifetime - age) / TrackFadeDuration, 0.0f, 1.0f);
        depth = glm::max(depth, glm::max(0.0f, .075f * shape * shape - covered) * fade);
    }
    return depth;
}
void render(const RenderContext&, const SceneState&) {}

void reset(SceneState& state) {
    state.snowmanPosition = glm::vec3(0.0f);
    forwardKey = backKey = leftKey = rightKey = false;
    tracks.clear(); distanceSinceTrack = 0.0f; elapsedSeconds = 0.0f;
}
void shutdown() {}
}


