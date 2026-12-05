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
    auto hitsHouse = [&](glm::vec2 center, glm::vec2 halfSize) {
        const glm::vec2 closest(glm::clamp(p.x, center.x-halfSize.x, center.x+halfSize.x),
                                glm::clamp(p.y, center.y-halfSize.y, center.y+halfSize.y));
        const glm::vec2 delta = p - closest;
        return glm::dot(delta, delta) < snowmanRadius * snowmanRadius;
    };
    auto hitsTree = [&](glm::vec2 center, float trunkRadius) {
        const glm::vec2 delta = p - center;
        const float clearance = snowmanRadius + trunkRadius;
        return glm::dot(delta, delta) < clearance * clearance;
    };
    if (hitsHouse({-.8f,0.0f},{.85f,.725f}) || hitsTree({1.55f,-.5f},.85f)) return true;
    const glm::vec2 homes[]={{0,3.2f},{4.68f,.5f},{4.68f,-4.9f},
                             {0,-7.6f},{-4.68f,-4.9f},{-4.68f,.5f}};
    for (const auto& home : homes)
        if (hitsHouse(home,{.76f,.96f})) return true;
    if (hitsTree({0.0f,-2.2f},.55f)) return true;
    for (int i=0;i<8;++i) {
        const float angle=6.2831853f*i/8.0f;
        const glm::vec2 tree(std::sin(angle)*10.7f,-2.2f+std::cos(angle)*10.7f);
        if (hitsTree(tree,.14f)) return true;
    }
    return false;
}
}
namespace Harim {
void initialize(SceneState&) {}
void update(SceneState& state, float deltaTime) {
    elapsedSeconds += std::max(deltaTime, 0.0f);
    tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [](const Track& t) {
        return elapsedSeconds - t.createdAt >= TrackLifetime;
    }), tracks.end());
    const float dt = glm::clamp(deltaTime, 0.0f, 0.1f);
    glm::vec2 center(state.snowmanPosition.x + 0.35f, state.snowmanPosition.z + 1.55f);

    if (state.firstPerson && state.trainCarIndex >= 0) {
        const float angle = state.timeSeconds * Village::TrainAngularSpeed - state.trainCarIndex * .34f;
        center = {std::sin(angle)*Village::TrainRadius,
                  Village::PlazaCenterZ + std::cos(angle)*Village::TrainRadius};
        state.snowmanPosition = glm::vec3(center.x-.35f,0.0f,center.y-1.55f);
        state.jumpHeight = Village::TrainDeckHeight;
        state.jumpVelocity = 0.0f;
        return;
    }

    if (state.firstPerson && state.jumpVelocity != 0.0f) {
        const float previousHeight = state.jumpHeight;
        state.jumpVelocity -= 15.0f * dt;
        state.jumpHeight += state.jumpVelocity * dt;
        if (state.jumpVelocity < 0.0f && previousHeight > Village::TrainDeckHeight &&
            state.jumpHeight <= Village::TrainDeckHeight) {
            float nearest = 1.15f * 1.15f;
            int nearestCar = -1;
            glm::vec2 nearestPosition(0.0f);
            for (int car=0;car<3;++car) {
                const float angle=state.timeSeconds*Village::TrainAngularSpeed-car*.34f;
                const glm::vec2 carPosition(std::sin(angle)*Village::TrainRadius,
                    Village::PlazaCenterZ+std::cos(angle)*Village::TrainRadius);
                const float distance=glm::dot(center-carPosition,center-carPosition);
                if(distance<nearest){nearest=distance;nearestCar=car;nearestPosition=carPosition;}
            }
            if(nearestCar>=0){
                state.trainCarIndex=nearestCar;
                center=nearestPosition;
                state.snowmanPosition=glm::vec3(center.x-.35f,0.0f,center.y-1.55f);
                state.jumpHeight=Village::TrainDeckHeight;
                state.jumpVelocity=0.0f;
                return;
            }
        }
        if(state.jumpHeight<=0.0f){state.jumpHeight=0.0f;state.jumpVelocity=0.0f;}
    }

    glm::vec3 direction(float(rightKey) - float(leftKey), 0.0f, float(backKey) - float(forwardKey));
    if (state.firstPerson) {
        const glm::vec3 forward(std::cos(state.firstPersonYaw), 0.0f, std::sin(state.firstPersonYaw));
        const glm::vec3 right(-forward.z, 0.0f, forward.x);
        direction = right * direction.x - forward * direction.z;
    }
    const float length = glm::length(direction);
    if (length == 0.0f) return;
    // Position is an offset from the original snowman location.
    glm::vec3 step = direction / length * (2.0f * dt);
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
void onKey(SceneState& state, int key, int action) {
    if (action != GLFW_PRESS && action != GLFW_RELEASE) return;
    const bool down = action == GLFW_PRESS;
    if(key==GLFW_KEY_SPACE && down && state.firstPerson){
        if(state.trainCarIndex>=0){state.trainCarIndex=-1;state.jumpVelocity=7.0f;}
        else if(state.jumpHeight<=0.001f && state.jumpVelocity<=0.0f) state.jumpVelocity=7.0f;
        return;
    }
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


