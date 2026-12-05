#include "WonwooModule.h"
#include "harim/HarimModule.h"
#include "Geometry.h"
#include "Shader.h"

#include <GL/glfw3.h>
#include <GL/glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr float TwoPi = 6.2831853f;

// -----------------------------------------------------------------------------
// 1. Snow-globe particle and fluid-swirl configuration (Y-up, origin, radius 5)
// -----------------------------------------------------------------------------
constexpr std::size_t SnowCount = 2000;
constexpr float DepositScale = 900.0f / static_cast<float>(SnowCount);
constexpr float SnowRadius = 4.82f;
constexpr float SpawnDiskRadius = 4.45f;
constexpr float FloorY = -0.045f;
constexpr float GroundY = 0.015f;
constexpr float SnowPointSize = 6.0f;
constexpr unsigned int SnowSeed = 2026;

enum class SnowState : unsigned char {
    Settled = 0,
    Airborne = 1
};

enum class SettledSurface : unsigned char {
    Floor = 0,
    Roof = 1,
    Tree = 2
};

struct SnowParticle {
    glm::vec3 position{ 0.0f };
    glm::vec3 velocity{ 0.0f };
    float terminalSpeed = 0.22f; // Slow water-globe settling speed (lighter specks linger longer)
    float size = 1.0f;           // Fine micro-flake scale
    float drag = 2.0f;           // Fluid drag coefficient
    float phase = 0.0f;          // Per-particle turbulence/tumble phase
    float shapeSeed = 0.0f;      // Organic irregular micro-flake silhouette seed
    float liftThreshold = 0.25f; // Energy threshold for staggered lift-off
    float liftHeight = 0.7f;     // Individual peak lift ratio (0.25..0.95) to disperse evenly in 3D
    float tumbleAngle = 0.0f;    // Current tumble rotation
    float settledBlend = 1.0f;   // 0 = airborne, 1 = settled
    SnowState state = SnowState::Settled;
    SettledSurface surface = SettledSurface::Floor;
};

std::vector<SnowParticle> particles;
std::vector<Vertex> snowVertices; // Shared 8-float Vertex layout (pos3 + props3 + data2)
std::mt19937 randomEngine(SnowSeed);
GLuint snowVAO = 0;
GLuint snowVBO = 0;
GLuint flakeProgram = 0;

// Water-globe fluid agitation & shake state (Space impulse + right-mouse drag)
bool rightWasDown = false;
double previousMouseX = 0.0;
double previousMouseY = 0.0;
float shakeStrength = 0.0f;
float shakeDirection = 1.0f;
float spaceShakeSign = 1.0f;
float swirlSpeed = 0.0f;       // Lingering tangential water circulation (rad/s)
float turbulenceEnergy = 0.0f; // Chaotic fluid agitation energy (0..1)
float wallUpdraft = 0.0f;      // Upward surge sweeping settled snow up the curved dome wall
glm::vec2 shakeKickDir{ 1.0f, 0.0f };
float continuousWakeBudget = 0.0f;
std::size_t airborneCount = 0;

// -----------------------------------------------------------------------------
// 2. Smooth day/night and house light transition factors (deltaTime-driven)
// -----------------------------------------------------------------------------
float nightFactor = 0.0f;
float houseLightFactor = 1.0f;

// -----------------------------------------------------------------------------
// 3. Snow accumulation state (ground height grid, roof snow, pine tree snow)
// -----------------------------------------------------------------------------
float snowDepth = 0.0f; // Exposed via Wonwoo::snowSurfaceDepth() for HarimModule
bool accumulationEnabled = true;

constexpr int Grid = 81;
constexpr float FloorHalf = 4.7f;
constexpr float Cell = 2.0f * FloorHalf / (Grid - 1);
float snowHeights[Grid][Grid] = {};

float roofSnow = 0.0f;
float treeSnow = 0.0f;
float titleTimer = 1.0f;

constexpr float VisibleMaxDepth = 0.42f;
constexpr float VisibleRoofDepth = 0.38f;

// Pine tree placement matching main.cpp exterior layout
constexpr float TreeX = 1.55f;
constexpr float TreeZ = -0.5f;
constexpr float TreeY[3] = { 1.05f, 1.65f, 2.15f };
constexpr float TreeR[3] = { 1.15f, 0.90f, 0.62f };
constexpr float TreeH[3] = { 1.40f, 1.25f, 1.05f };

// -----------------------------------------------------------------------------
// 4. House light geometry (window panes, mullions, and warm snow spill rings)
// -----------------------------------------------------------------------------
GLuint lightVAO = 0;
GLuint lightVBO = 0;
constexpr int GlowRings = 24;
constexpr int GlowSegments = 48;
constexpr int RingVertices = GlowSegments * 6;
constexpr int WindowPaneVertices = 12;
constexpr int WindowFrameVertices = 24;
constexpr int GlowStartVertex = WindowPaneVertices + WindowFrameVertices;

// -----------------------------------------------------------------------------
// 5. Procedural textured surfaces (house wall, roof shingles, ground snow)
// -----------------------------------------------------------------------------
GLuint surfaceProgram = 0;
GLuint surfaceVAO[3] = {};
GLuint surfaceVBO[3] = {};
GLuint surfaceTex[3] = {};
GLuint trailVBO = 0;
GLsizei surfaceCount[3] = {};

constexpr int GroundGrid = 128;
constexpr int RadialSteps = 64;
constexpr int AngularSteps = 192;
std::vector<Vertex> groundVertices;
std::vector<float> groundHeightsBuf;
std::vector<float> trailGridBuf;
std::vector<float> trailVerticesBuf;

// -----------------------------------------------------------------------------
// 6. Translucent glass dome Fresnel / specular pass
// -----------------------------------------------------------------------------
GLuint domeProgram = 0;
GLuint domeVAO = 0;
GLuint domeVBO = 0;
GLsizei domeVertexCount = 0;

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
float randomFloat(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(randomEngine);
}

GLuint tryLoadProgram(const std::string& vertPath, const std::string& fragPath) {
    try {
        return loadProgram(vertPath, fragPath);
    } catch (const std::exception& e) {
        std::cerr << "[WonwooModule] Shader load failed (" << vertPath << ", " << fragPath << "): "
                  << e.what() << '\n';
        return 0;
    }
}

int gridIndex(float coord) {
    return glm::clamp(static_cast<int>(std::floor((coord + FloorHalf) / Cell + 0.5f)), 0, Grid - 1);
}

float groundHeight(float x, float z) {
    return snowHeights[gridIndex(z)][gridIndex(x)];
}

float floorSurfaceY(float x, float z) {
    return FloorY + groundHeight(x, z) + 0.018f;
}

float roofHeight(float x, float z) {
    const float thickness = glm::max(0.0f, roofSnow - 0.16f) * VisibleRoofDepth / (VisibleRoofDepth - 0.16f);
    const float rx = 1.35f + thickness * 0.65f;
    const float rz = 1.30f + thickness * 0.65f;
    const float q = std::sqrt((x + 0.8f) * (x + 0.8f) / (rx * rx) + z * z / (rz * rz));
    return q <= 1.0f ? 1.875f - 0.85f * q + thickness * (1.0f - q) : -100.0f;
}

float treeHeight(float x, float z) {
    const float r = std::sqrt((x - TreeX) * (x - TreeX) + (z - TreeZ) * (z - TreeZ));
    float h = -100.0f;
    for (int k = 0; k < 3; ++k) {
        if (r <= TreeR[k]) {
            h = glm::max(h, TreeY[k] + TreeH[k] * (0.5f - r / TreeR[k]));
        }
    }
    return h;
}

bool insideHouseFootprint(float x, float z, float margin = 0.04f) {
    return std::abs(x + 0.8f) < (0.85f + margin) && std::abs(z) < (0.725f + margin);
}

void pushOutsideCabinWalls(glm::vec3& pos, glm::vec3& vel) {
    // Exterior cabin wall box: center (-0.8, 0.55, 0.0), half-extents (0.85, 0.55, 0.725).
    if (pos.y > 1.12f) return;
    const float dx = pos.x + 0.8f;
    const float dz = pos.z;
    const float hx = 0.89f;
    const float hz = 0.765f;
    if (std::abs(dx) < hx && std::abs(dz) < hz) {
        const float px = hx - std::abs(dx);
        const float pz = hz - std::abs(dz);
        if (px < pz) {
            const float s = dx >= 0.0f ? 1.0f : -1.0f;
            pos.x = -0.8f + s * hx;
            if (vel.x * s < 0.0f) vel.x = 0.0f;
        } else {
            const float s = dz >= 0.0f ? 1.0f : -1.0f;
            pos.z = s * hz;
            if (vel.z * s < 0.0f) vel.z = 0.0f;
        }
    }
}

void resetShake() {
    rightWasDown = false;
    previousMouseX = 0.0;
    previousMouseY = 0.0;
    shakeStrength = 0.0f;
    shakeDirection = 1.0f;
    spaceShakeSign = 1.0f;
    swirlSpeed = 0.0f;
    turbulenceEnergy = 0.0f;
    wallUpdraft = 0.0f;
    shakeKickDir = glm::vec2(1.0f, 0.0f);
    continuousWakeBudget = 0.0f;
}

void launchParticleFromRest(SnowParticle& p, float intensity, float swirlSign) {
    p.state = SnowState::Airborne;
    // Re-roll peak lift height on every shake so flakes disperse smoothly across all altitudes.
    p.liftHeight = randomFloat(0.24f, 0.94f);

    const float r = std::sqrt(p.position.x * p.position.x + p.position.z * p.position.z);
    const glm::vec2 radial = r > 0.05f
        ? glm::vec2(p.position.x / r, p.position.z / r)
        : glm::vec2(std::cos(p.phase), std::sin(p.phase));
    const glm::vec2 tangent(-radial.y * swirlSign, radial.x * swirlSign);

    // Wide independent speed spread prevents particles from rising together in a sheet or clump.
    const float upSpeed = glm::mix(1.4f, 5.2f, p.liftHeight) * (0.55f + 0.55f * intensity) * randomFloat(0.70f, 1.25f);
    const float tangSpeed = randomFloat(0.5f, 2.8f) * (0.45f + 0.55f * intensity);
    // Bias outer flakes inward toward the center volume so the center receives rich snowfall too.
    const float radBias = (r > 2.2f) ? randomFloat(-2.8f, 0.25f) : randomFloat(-1.1f, 1.6f);
    const float radSpeed = radBias * (0.55f + 0.45f * intensity);

    const glm::vec2 horiz = tangent * tangSpeed + radial * radSpeed + shakeKickDir * randomFloat(-0.5f, 1.1f) * intensity;
    p.position.y += randomFloat(0.03f, 0.14f);
    p.velocity = glm::vec3(
        horiz.x + randomFloat(-1.2f, 1.2f) * intensity,
        upSpeed,
        horiz.y + randomFloat(-1.2f, 1.2f) * intensity);
}

void triggerSpaceShake(const SceneState& state) {
    // In first-person mode Space is reserved for jumping in HarimModule.
    if (state.firstPerson) return;

    spaceShakeSign = -spaceShakeSign;
    shakeDirection = spaceShakeSign;
    const float kickAngle = randomFloat(0.0f, TwoPi);
    shakeKickDir = glm::vec2(std::cos(kickAngle), std::sin(kickAngle));

    shakeStrength = 1.0f;
    turbulenceEnergy = 1.0f;
    wallUpdraft = 0.85f;
    swirlSpeed = spaceShakeSign * randomFloat(1.7f, 2.4f);

    // Stagger lift thresholds freshly each shake so settled snow disperses continuously rather than as one wave.
    for (auto& p : particles) {
        if (p.state == SnowState::Settled) {
            p.liftThreshold = randomFloat(0.08f, 0.72f);
        } else {
            p.liftHeight = randomFloat(0.24f, 0.94f);
            const float scatterAngle = randomFloat(0.0f, TwoPi);
            const float scatterMag = randomFloat(0.8f, 2.8f);
            p.velocity += glm::vec3(
                std::cos(scatterAngle) * scatterMag,
                randomFloat(0.6f, 2.6f),
                std::sin(scatterAngle) * scatterMag);
        }
    }
}

void updateShakeInput(float elapsed, float dt, bool allowShake) {
    GLFWwindow* window = glfwGetCurrentContext();
    float mouseAgitation = 0.0f;

    if (window && allowShake && glfwGetWindowAttrib(window, GLFW_FOCUSED)) {
        double x = 0.0, y = 0.0;
        glfwGetCursorPos(window, &x, &y);
        const bool down = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        if (down && rightWasDown) {
            const float safeElapsed = glm::max(elapsed, 0.001f);
            const float vx = static_cast<float>((x - previousMouseX) / safeElapsed);
            const float vy = static_cast<float>((y - previousMouseY) / safeElapsed);
            const float speed = std::sqrt(vx * vx + vy * vy);
            mouseAgitation = glm::clamp((speed - 35.0f) / 360.0f, 0.0f, 1.0f);
            if (mouseAgitation > 0.04f) {
                shakeDirection = (std::abs(vx) > 5.0f) ? (vx > 0.0f ? 1.0f : -1.0f) : shakeDirection;
                const float invLen = 1.0f / glm::max(speed, 1.0f);
                shakeKickDir = glm::vec2(vx * invLen, vy * invLen);
                // Pump energy into the water globe proportional to shake vigor.
                turbulenceEnergy = glm::max(turbulenceEnergy, mouseAgitation);
                wallUpdraft = glm::max(wallUpdraft, mouseAgitation * 0.95f);
                const float targetSwirl = shakeDirection * (1.2f + 2.2f * mouseAgitation);
                swirlSpeed += (targetSwirl - swirlSpeed) * (1.0f - std::exp(-12.0f * dt));
            }
        }
        previousMouseX = x;
        previousMouseY = y;
        rightWasDown = down;
    } else {
        rightWasDown = false;
    }

    // Fluid inertia decay: brief updraft fades fast so flakes do not pile up at the dome top.
    wallUpdraft *= std::exp(-2.4f * dt);
    if (wallUpdraft < 0.002f) wallUpdraft = 0.0f;

    turbulenceEnergy *= std::exp(-0.38f * dt);
    if (turbulenceEnergy < 0.002f) turbulenceEnergy = 0.0f;

    swirlSpeed *= std::exp(-0.46f * dt);
    if (std::abs(swirlSpeed) < 0.005f) swirlSpeed = 0.0f;

    const float targetShake = glm::max(mouseAgitation, wallUpdraft);
    const float rate = targetShake > shakeStrength ? 18.0f : 1.15f;
    shakeStrength += (targetShake - shakeStrength) * (1.0f - std::exp(-rate * dt));
    if (shakeStrength < 0.002f) shakeStrength = 0.0f;
}

SnowParticle makeBaseParticle() {
    SnowParticle p;
    // Wide spread of fine micro-flakes: lighter fine specks float slowly and linger longest.
    const float u = randomFloat(0.0f, 1.0f);
    p.size = glm::mix(0.52f, 1.38f, u * u);
    p.terminalSpeed = glm::mix(0.11f, 0.36f, u) * randomFloat(0.85f, 1.15f);
    p.drag = glm::mix(2.6f, 1.45f, u);
    p.phase = randomFloat(0.0f, TwoPi * 4.0f);
    p.shapeSeed = randomFloat(0.0f, 1.0f);
    p.liftThreshold = randomFloat(0.08f, 0.72f);
    p.liftHeight = randomFloat(0.24f, 0.94f);
    p.tumbleAngle = randomFloat(0.0f, TwoPi);
    p.velocity = glm::vec3(0.0f);
    return p;
}

// Initial resting snow distribution: even coverage across center & outer floor + roof/tree dusting.
SnowParticle initialSettledParticle() {
    SnowParticle p = makeBaseParticle();
    p.state = SnowState::Settled;
    p.settledBlend = 1.0f;

    const float bucket = randomFloat(0.0f, 1.0f);
    if (bucket < 0.34f) {
        // Center and inner yard resting snow (around cabin, snowman, and pine tree).
        float x = 0.0f, z = 0.0f;
        do {
            const float angle = randomFloat(0.0f, TwoPi);
            const float r = std::sqrt(randomFloat(0.0f, 1.0f)) * 2.55f;
            x = r * std::cos(angle);
            z = r * std::sin(angle);
        } while (insideHouseFootprint(x, z, 0.06f));
        p.position = glm::vec3(x, floorSurfaceY(x, z), z);
        p.surface = SettledSurface::Floor;
    } else if (bucket < 0.86f) {
        // Evenly scattered snow across the full snowfield floor outside the house.
        float x = 0.0f, z = 0.0f;
        do {
            const float angle = randomFloat(0.0f, TwoPi);
            const float r = std::sqrt(randomFloat(0.0f, 1.0f)) * 4.55f;
            x = r * std::cos(angle);
            z = r * std::sin(angle);
        } while (insideHouseFootprint(x, z, 0.06f));
        p.position = glm::vec3(x, floorSurfaceY(x, z), z);
        p.surface = SettledSurface::Floor;
    } else if (bucket < 0.94f) {
        // Light snow dusting resting on the cabin roof.
        const float angle = randomFloat(0.0f, TwoPi);
        const float r = std::sqrt(randomFloat(0.04f, 0.92f));
        const float x = -0.8f + 1.32f * r * std::cos(angle);
        const float z = 1.26f * r * std::sin(angle);
        p.position = glm::vec3(x, roofHeight(x, z) + 0.02f, z);
        p.surface = SettledSurface::Roof;
    } else {
        // Light snow specks resting on the pine tree tiers.
        const float angle = randomFloat(0.0f, TwoPi);
        const float r = std::sqrt(randomFloat(0.05f, 0.95f)) * TreeR[0];
        const float x = TreeX + r * std::cos(angle);
        const float z = TreeZ + r * std::sin(angle);
        const float ty = treeHeight(x, z);
        if (ty > 0.2f) {
            p.position = glm::vec3(x, ty + 0.02f, z);
            p.surface = SettledSurface::Tree;
        } else {
            p.position = glm::vec3(x, floorSurfaceY(x, z), z);
            p.surface = SettledSurface::Floor;
        }
    }

    return p;
}

void respawnParticleAtTop(SnowParticle& p) {
    float x = 0.0f, z = 0.0f;
    // Ensure rich snowfall directly over the central yard as well as the outer perimeter.
    if (randomFloat(0.0f, 1.0f) < 0.35f) {
        const float angle = randomFloat(0.0f, TwoPi);
        const float r = std::sqrt(randomFloat(0.0f, 1.0f)) * 2.45f;
        x = r * std::cos(angle);
        z = r * std::sin(angle);
    } else {
        do {
            x = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
            z = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
        } while (x * x + z * z > SpawnDiskRadius * SpawnDiskRadius);
    }
    const float maxY = std::sqrt(glm::max(0.04f, SnowRadius * SnowRadius - x * x - z * z)) - 0.08f;
    // Slight vertical stagger near the upper cap so flakes enter smoothly over center and sides.
    const float y = maxY - randomFloat(0.0f, glm::min(0.65f, maxY * 0.25f));
    p.position = glm::vec3(x, y, z);
    p.velocity = glm::vec3(randomFloat(-0.15f, 0.15f), -p.terminalSpeed, randomFloat(-0.15f, 0.15f));
    p.state = SnowState::Airborne;
    p.settledBlend = 0.0f;
}

void resetParticles() {
    resetShake();
    randomEngine.seed(SnowSeed);
    particles.resize(SnowCount);
    snowVertices.resize(SnowCount);
    for (auto& p : particles) p = initialSettledParticle();
    airborneCount = 0;
}

// -----------------------------------------------------------------------------
// Snow accumulation helpers
// -----------------------------------------------------------------------------
void depositSnow(float x, float z) {
    if (insideHouseFootprint(x, z, 0.0f)) return;
    const int ix = gridIndex(x);
    const int iz = gridIndex(z);
    for (int j = -4; j <= 4; ++j) {
        for (int i = -4; i <= 4; ++i) {
            const int a = ix + i;
            const int b = iz + j;
            if (a < 0 || a >= Grid || b < 0 || b >= Grid) continue;
            const float wx = a * Cell - FloorHalf;
            const float wz = b * Cell - FloorHalf;
            if (wx * wx + wz * wz > FloorHalf * FloorHalf) continue;
            if (insideHouseFootprint(wx, wz, 0.0f)) continue;
            const float weight = std::exp(-0.22f * static_cast<float>(i * i + j * j));
            snowHeights[b][a] = glm::min(VisibleMaxDepth, snowHeights[b][a] + 0.011f * weight);
        }
    }
}

void growVisibleSnow(float dt) {
    for (int z = 0; z < Grid; ++z) {
        for (int x = 0; x < Grid; ++x) {
            const float wx = x * Cell - FloorHalf;
            const float wz = z * Cell - FloorHalf;
            if (wx * wx + wz * wz > 4.55f * 4.55f) continue;
            if (std::abs(wx + 0.8f) < 0.95f && std::abs(wz) < 0.85f) continue;
            const float mound = 0.5f + 0.5f * std::sin(wx * 2.4f) * std::cos(wz * 2.1f);
            const float cap = 0.08f + 0.30f * mound * mound;
            float& h = snowHeights[z][x];
            if (h < cap) {
                h = glm::min(cap, h + dt * (0.002f + 0.006f * mound));
            }
        }
    }
    roofSnow = glm::min(VisibleRoofDepth, roofSnow + 0.006f * dt);
    treeSnow = glm::min(1.0f, treeSnow + 0.035f * dt);
}

void previewSnow() {
    for (auto& row : snowHeights) {
        for (auto& h : row) h = 0.0f;
    }
    roofSnow = 0.0f;
    growVisibleSnow(100.0f);
    roofSnow = VisibleRoofDepth;
    treeSnow = 1.0f;
    snowDepth = VisibleMaxDepth;
}

void updateWindowTitle(const SceneState& state, float dt) {
    titleTimer += dt;
    if (titleTimer < 0.25f) return;
    titleTimer = 0.0f;
    if (GLFWwindow* w = glfwGetCurrentContext()) {
        const int floatingPct = static_cast<int>(100.0f * static_cast<float>(airborneCount) / static_cast<float>(SnowCount) + 0.5f);
        std::string title = "SnowDome | ";
        title += state.night ? "Night" : "Day";
        title += state.houseLight ? " | Light:ON" : " | Light:OFF";
        title += state.snowEnabled ? " | Snow:ON" : " | Snow:OFF";
        title += " | Swirl:" + std::to_string(floatingPct) + "%";
        title += accumulationEnabled ? " | Accum:ON" : " | Accum:OFF";
        title += " | Dome:";
        title += state.domeVisible ? (std::to_string(static_cast<int>(state.domeAlpha * 100.0f + 0.5f)) + "%") : "OFF";
        glfwSetWindowTitle(w, title.c_str());
    }
}

// -----------------------------------------------------------------------------
// Initialization routines
// -----------------------------------------------------------------------------
void initializeHouseLight() {
    if (lightVAO) return;
    std::vector<Vertex> vertices;
    auto addQuad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n) {
        for (const auto& p : { a, b, c, a, c, d }) {
            vertices.push_back(Vertex{ p, n, glm::vec2(0.0f) });
        }
    };

    // Front window panes at z = 0.772 (in front of main.cpp windows at z = 0.77).
    for (float cx : { -1.28f, -0.30f }) {
        addQuad(
            { cx - 0.15f, 0.53f, 0.772f },
            { cx + 0.15f, 0.53f, 0.772f },
            { cx + 0.15f, 0.83f, 0.772f },
            { cx - 0.15f, 0.83f, 0.772f },
            { 0.0f, 0.0f, 1.0f });
    }

    // Window cross-bar mullions at z = 0.774.
    for (float cx : { -1.28f, -0.30f }) {
        addQuad(
            { cx - 0.014f, 0.53f, 0.774f },
            { cx + 0.014f, 0.53f, 0.774f },
            { cx + 0.014f, 0.83f, 0.774f },
            { cx - 0.014f, 0.83f, 0.774f },
            { 0.0f, 0.0f, 1.0f });
        addQuad(
            { cx - 0.15f, 0.666f, 0.774f },
            { cx + 0.15f, 0.666f, 0.774f },
            { cx + 0.15f, 0.694f, 0.774f },
            { cx - 0.15f, 0.694f, 0.774f },
            { 0.0f, 0.0f, 1.0f });
    }

    // Concentric rings for soft warm ground spill in front of the cabin.
    auto glowPoint = [](float r, float a) {
        return glm::vec3(-0.79f + 1.35f * r * std::cos(a), -0.042f, 1.48f + 0.78f * r * std::sin(a));
    };
    for (int i = 0; i < GlowRings; ++i) {
        const float r0 = static_cast<float>(i) / GlowRings;
        const float r1 = static_cast<float>(i + 1) / GlowRings;
        for (int j = 0; j < GlowSegments; ++j) {
            const float a = TwoPi * j / GlowSegments;
            const float b = TwoPi * (j + 1) / GlowSegments;
            addQuad(glowPoint(r0, a), glowPoint(r0, b), glowPoint(r1, b), glowPoint(r1, a), { 0.0f, 1.0f, 0.0f });
        }
    }

    GLint oldVAO = 0, oldVBO = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);

    glGenVertexArrays(1, &lightVAO);
    glGenBuffers(1, &lightVBO);
    glBindVertexArray(lightVAO);
    glBindBuffer(GL_ARRAY_BUFFER, lightVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);

    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
}

void buildProceduralTexture(int kind, int size, std::vector<unsigned char>& pixels, std::mt19937& rng) {
    pixels.resize(static_cast<std::size_t>(size) * size * 3);
    std::uniform_int_distribution<int> grainDist(-10, 10);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            int r = 0, g = 0, b = 0;
            const int noise = grainDist(rng);

            if (kind == 0) {
                // House wall: horizontal cabin timber planks (u = horizontal, v = vertical).
                const int plankHeight = 32;
                const int plankRow = y / plankHeight;
                const int localY = y % plankHeight;
                const int jointX = (x + (plankRow % 2) * 96) % 192;
                const bool horizSeam = (localY < 2) || (localY == plankHeight - 1);
                const bool vertSeam = (jointX < 2);
                const float wave = std::sin(x * 0.08f + plankRow * 1.7f + std::sin(y * 0.25f) * 1.4f);
                const int shade = static_cast<int>(10.0f * wave) + ((plankRow * 17) % 15 - 7);

                if (horizSeam || vertSeam) {
                    r = 78; g = 40; b = 22;
                } else {
                    r = 162 + shade;
                    g = 94 + shade / 2;
                    b = 54 + shade / 3;
                }
            } else if (kind == 1) {
                // House roof: staggered overlapping shingles with edge shadow.
                const int tileH = 32;
                const int tileW = 32;
                const int row = y / tileH;
                const int ly = y % tileH;
                const int lx = (x + (row % 2) * (tileW / 2)) % tileW;
                const bool seam = (ly < 3) || (lx < 2);
                const int bevel = (ly < 7) ? -14 : (ly > tileH - 5 ? 8 : 0);
                const int tone = ((row * 13 + (x / tileW) * 7) % 14) - 7;

                if (seam) {
                    r = 52; g = 28; b = 24;
                } else {
                    r = 108 + bevel + tone;
                    g = 56 + bevel / 2 + tone / 2;
                    b = 45 + bevel / 2 + tone / 2;
                }
            } else {
                // Ground snowfield: soft wind-drifted snow grain and subtle frost sparkle.
                const float drift = 6.0f * std::sin(x * 0.07f + std::cos(y * 0.05f) * 2.0f)
                                  + 4.0f * std::cos(y * 0.09f - x * 0.04f);
                const bool sparkle = ((x * 37 + y * 91) % 997) < 6;
                const int d = static_cast<int>(drift) + noise / 2 + (sparkle ? 18 : 0);
                r = 226 + d;
                g = 236 + d;
                b = 248 + d / 2;
            }

            const std::size_t idx = (static_cast<std::size_t>(y) * size + x) * 3;
            pixels[idx + 0] = static_cast<unsigned char>(glm::clamp(r + noise / 2, 0, 255));
            pixels[idx + 1] = static_cast<unsigned char>(glm::clamp(g + noise / 2, 0, 255));
            pixels[idx + 2] = static_cast<unsigned char>(glm::clamp(b + noise / 2, 0, 255));
        }
    }
}

void initializeSurfaces() {
    if (surfaceProgram) return;
    surfaceProgram = tryLoadProgram("shaders/wonwoo_surface.vert", "shaders/wonwoo_surface.frag");
    if (!surfaceProgram) return;

    GLint oldVAO = 0, oldVBO = 0, oldActive = 0, oldTex = 0, oldUnpack = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTex);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &oldUnpack);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    // 0: House walls (normalize UVs so horizontal planks wrap evenly around all four walls).
    std::vector<Vertex> houseBox = Geometry::makeBox();
    for (auto& v : houseBox) {
        if (std::abs(v.normal.z) > 0.5f) {
            v.uv = glm::vec2((v.position.x + 0.5f) * 2.0f, (v.position.y + 0.5f) * 1.5f);
        } else if (std::abs(v.normal.x) > 0.5f) {
            v.uv = glm::vec2((v.position.z + 0.5f) * 1.7f, (v.position.y + 0.5f) * 1.5f);
        } else {
            v.uv = glm::vec2(v.position.x + 0.5f, v.position.z + 0.5f);
        }
    }

    // 1: House roof and pine snow cone.
    std::vector<Vertex> roofCone = Geometry::makeCone();

    // 2: Circular radial snowfield disk supporting dynamic snow mounds and footprints.
    std::vector<Vertex> diskMesh;
    diskMesh.reserve(static_cast<std::size_t>(AngularSteps) * 3 +
                     static_cast<std::size_t>(RadialSteps - 1) * AngularSteps * 6);
    auto groundPoint = [](int ring, int segment) {
        const float angle = TwoPi * segment / AngularSteps;
        const float radius = 0.5f * ring / RadialSteps;
        const float x = radius * std::cos(angle);
        const float z = radius * std::sin(angle);
        return Vertex{ { x, 0.0f, z }, { 0.0f, 1.0f, 0.0f }, { x + 0.5f, z + 0.5f } };
    };
    const Vertex diskCenter{ { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.5f, 0.5f } };
    for (int i = 0; i < AngularSteps; ++i) {
        diskMesh.insert(diskMesh.end(), { diskCenter, groundPoint(1, i + 1), groundPoint(1, i) });
    }
    for (int ring = 1; ring < RadialSteps; ++ring) {
        for (int i = 0; i < AngularSteps; ++i) {
            const Vertex a = groundPoint(ring, i);
            const Vertex b = groundPoint(ring, i + 1);
            const Vertex c = groundPoint(ring + 1, i + 1);
            const Vertex d = groundPoint(ring + 1, i);
            diskMesh.insert(diskMesh.end(), { a, b, c, a, c, d });
        }
    }
    groundVertices = diskMesh;
    groundHeightsBuf.resize(static_cast<std::size_t>(GroundGrid + 1) * (GroundGrid + 1));
    trailGridBuf.resize(static_cast<std::size_t>(GroundGrid + 1) * (GroundGrid + 1));
    trailVerticesBuf.resize(groundVertices.size());

    std::vector<Vertex>* meshes[3] = { &houseBox, &roofCone, &groundVertices };

    glGenVertexArrays(3, surfaceVAO);
    glGenBuffers(3, surfaceVBO);
    glGenTextures(3, surfaceTex);
    glGenBuffers(1, &trailVBO);

    // Bind Harim footprint trail attribute (location = 3) on the ground VAO.
    glBindVertexArray(surfaceVAO[2]);
    glBindBuffer(GL_ARRAY_BUFFER, trailVBO);
    glBufferData(GL_ARRAY_BUFFER, groundVertices.size() * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(float), nullptr);
    glEnableVertexAttribArray(3);

    std::mt19937 texRng(781);
    constexpr int TexSize = 256;
    std::vector<unsigned char> pixels;

    for (int k = 0; k < 3; ++k) {
        const auto& mesh = *meshes[k];
        surfaceCount[k] = static_cast<GLsizei>(mesh.size());

        glBindVertexArray(surfaceVAO[k]);
        glBindBuffer(GL_ARRAY_BUFFER, surfaceVBO[k]);
        const GLenum usage = (k == 2) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
        glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(Vertex), mesh.data(), usage);

        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
        glEnableVertexAttribArray(2);

        // Procedural texture upload & sampling parameters (no external image files or loaders).
        buildProceduralTexture(k, TexSize, pixels, texRng);
        glBindTexture(GL_TEXTURE_2D, surfaceTex[k]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, TexSize, TexSize, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glGenerateMipmap(GL_TEXTURE_2D);
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, oldUnpack);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(oldTex));
    glActiveTexture(static_cast<GLenum>(oldActive));
    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
}

void initializeFlakes() {
    if (!flakeProgram) {
        flakeProgram = tryLoadProgram("shaders/wonwoo_flake.vert", "shaders/wonwoo_flake.frag");
    }
    if (snowVAO != 0) return;

    GLint oldVAO = 0, oldVBO = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);

    glGenVertexArrays(1, &snowVAO);
    glGenBuffers(1, &snowVBO);
    glBindVertexArray(snowVAO);
    glBindBuffer(GL_ARRAY_BUFFER, snowVBO);
    glBufferData(GL_ARRAY_BUFFER, SnowCount * sizeof(Vertex), nullptr, GL_DYNAMIC_DRAW);

    // Fixed shared attribute layout: location 0 (position), 1 (flakeProps), 2 (flakeData).
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glEnableVertexAttribArray(2);

    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
}

void initializeDomeGlass() {
    if (!domeProgram) {
        domeProgram = tryLoadProgram("shaders/wonwoo_dome.vert", "shaders/wonwoo_dome.frag");
    }
    if (domeVAO != 0) return;

    const std::vector<Vertex> hemi = Geometry::makeHemisphere(48, 24);
    domeVertexCount = static_cast<GLsizei>(hemi.size());

    GLint oldVAO = 0, oldVBO = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);

    glGenVertexArrays(1, &domeVAO);
    glGenBuffers(1, &domeVBO);
    glBindVertexArray(domeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, domeVBO);
    glBufferData(GL_ARRAY_BUFFER, hemi.size() * sizeof(Vertex), hemi.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glEnableVertexAttribArray(2);

    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
}

// -----------------------------------------------------------------------------
// Rendering passes
// -----------------------------------------------------------------------------
void renderSurfaces(const RenderContext& ctx, const SceneState& state) {
    if (!surfaceProgram || !ctx.view || !ctx.projection) return;

    GLint oldProg = 0, oldVAO = 0, oldVBO = 0, oldActive = 0, oldTex = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTex);

    const GLboolean oldOffset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    GLfloat oldFactor = 0.0f, oldUnits = 0.0f;
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &oldFactor);
    glGetFloatv(GL_POLYGON_OFFSET_UNITS, &oldUnits);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -2.0f);

    glUseProgram(surfaceProgram);
    auto loc = [](const char* name) { return glGetUniformLocation(surfaceProgram, name); };

    glUniformMatrix4fv(loc("uView"), 1, GL_FALSE, glm::value_ptr(*ctx.view));
    glUniformMatrix4fv(loc("uProjection"), 1, GL_FALSE, glm::value_ptr(*ctx.projection));
    glUniform3fv(loc("uCameraPos"), 1, glm::value_ptr(ctx.cameraPosition));
    glUniform1i(loc("uTexture"), 0);
    glUniform1f(loc("uNightFactor"), nightFactor);
    glUniform1f(loc("uHouseLight"), houseLightFactor);
    glUniform1f(loc("uSnowDepth"), snowDepth);
    glUniform1f(loc("uRoofCover"), glm::clamp(roofSnow / 0.16f, 0.0f, 1.0f));
    glUniform1i(loc("uFirstPerson"), state.firstPerson ? 1 : 0);

    // Update dynamic snowfield elevation and Harim footprint trails.
    constexpr int side = GroundGrid + 1;
    const float groundWidth = state.firstPerson ? 26.4f : 9.4f;
    const float cell = groundWidth / GroundGrid;
    const float fpUniformSnow = glm::min(snowDepth * 0.25f, 0.03f);

    for (int z = 0; z < side; ++z) {
        for (int x = 0; x < side; ++x) {
            const glm::vec2 point(-groundWidth * 0.5f + x * cell, -groundWidth * 0.5f + z * cell);
            float accumulated = 0.0f;
            if (state.firstPerson) {
                accumulated = fpUniformSnow;
            } else if (std::abs(point.x) <= FloorHalf && std::abs(point.y) <= FloorHalf) {
                accumulated = groundHeight(point.x, point.y);
            }
            groundHeightsBuf[z * side + x] = Harim::snowIndentation(point, snowDepth) - accumulated;
            trailGridBuf[z * side + x] = Harim::snowTrailAmount(point);
        }
    }

    for (std::size_t i = 0; i < groundVertices.size(); ++i) {
        auto& vertex = groundVertices[i];
        const int x = glm::clamp(static_cast<int>(vertex.uv.x * GroundGrid + 0.5f), 0, GroundGrid);
        const int z = glm::clamp(static_cast<int>(vertex.uv.y * GroundGrid + 0.5f), 0, GroundGrid);
        const int xl = glm::max(0, x - 1), xr = glm::min(GroundGrid, x + 1);
        const int zl = glm::max(0, z - 1), zr = glm::min(GroundGrid, z + 1);
        const float dx = (groundHeightsBuf[z * side + xr] - groundHeightsBuf[z * side + xl]) / ((xr - xl) * cell);
        const float dz = (groundHeightsBuf[zr * side + x] - groundHeightsBuf[zl * side + x]) / ((zr - zl) * cell);
        vertex.position.y = -groundHeightsBuf[z * side + x];
        vertex.normal = glm::normalize(glm::vec3(dx * groundWidth, 1.0f, dz * groundWidth));
        trailVerticesBuf[i] = trailGridBuf[z * side + x];
    }

    glBindBuffer(GL_ARRAY_BUFFER, surfaceVBO[2]);
    glBufferSubData(GL_ARRAY_BUFFER, 0, groundVertices.size() * sizeof(Vertex), groundVertices.data());
    glBindBuffer(GL_ARRAY_BUFFER, trailVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, trailVerticesBuf.size() * sizeof(float), trailVerticesBuf.data());

    const glm::vec3 positions[3] = { { -0.8f, 0.55f, 0.0f }, { -0.8f, 1.45f, 0.0f }, { 0.0f, FloorY, 0.0f } };
    const glm::vec3 scales[3] = { { 1.7f, 1.1f, 1.45f }, { 1.35f, 0.85f, 1.3f }, { groundWidth, 1.0f, groundWidth } };

    for (int k = 0; k < 3; ++k) {
        if (state.firstPerson && k < 2) continue;
        const glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.0f), positions[k]), scales[k]);
        glUniformMatrix4fv(loc("uModel"), 1, GL_FALSE, glm::value_ptr(m));
        glUniform1i(loc("uKind"), k);
        glBindTexture(GL_TEXTURE_2D, surfaceTex[k]);
        glBindVertexArray(surfaceVAO[k]);
        glDrawArrays(GL_TRIANGLES, 0, surfaceCount[k]);
    }

    if (!state.firstPerson) {
        // Thick snow cap layer on the cabin roof.
        if (roofSnow > 0.16f) {
            const float thickness = (roofSnow - 0.16f) * VisibleRoofDepth / (VisibleRoofDepth - 0.16f);
            const glm::mat4 m = glm::scale(
                glm::translate(glm::mat4(1.0f), glm::vec3(-0.8f, 1.45f + thickness * 0.5f, 0.0f)),
                glm::vec3(1.35f + thickness * 0.65f, 0.85f + thickness, 1.3f + thickness * 0.65f));
            glBindTexture(GL_TEXTURE_2D, surfaceTex[1]);
            glUniformMatrix4fv(loc("uModel"), 1, GL_FALSE, glm::value_ptr(m));
            glUniform1i(loc("uKind"), 3);
            glBindVertexArray(surfaceVAO[1]);
            glDrawArrays(GL_TRIANGLES, 0, surfaceCount[1]);
        }

        // Three-tier snow overlay on the exterior pine tree.
        if (treeSnow > 0.001f) {
            glUniform1f(loc("uTreeCover"), treeSnow);
            glUniform1i(loc("uKind"), 4);
            glBindTexture(GL_TEXTURE_2D, surfaceTex[1]);
            glBindVertexArray(surfaceVAO[1]);
            for (int k = 0; k < 3; ++k) {
                const float puff = 0.025f * treeSnow;
                const glm::mat4 m = glm::scale(
                    glm::translate(glm::mat4(1.0f), glm::vec3(TreeX, TreeY[k] + puff * 0.5f, TreeZ)),
                    glm::vec3(TreeR[k] + puff, TreeH[k] + puff, TreeR[k] + puff));
                glUniformMatrix4fv(loc("uModel"), 1, GL_FALSE, glm::value_ptr(m));
                glDrawArrays(GL_TRIANGLES, 0, surfaceCount[1]);
            }
        }
    }

    glPolygonOffset(oldFactor, oldUnits);
    if (!oldOffset) glDisable(GL_POLYGON_OFFSET_FILL);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(oldTex));
    glActiveTexture(static_cast<GLenum>(oldActive));
    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
    glUseProgram(static_cast<GLuint>(oldProg));
}

void renderHouseLight(const RenderContext& ctx, const SceneState& state) {
    if (state.firstPerson || !ctx.program || !lightVAO) return;

    GLint oldProgram = 0, oldVAO = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);

    const GLint modelLoc = glGetUniformLocation(ctx.program, "uModel");
    const GLint colorLoc = glGetUniformLocation(ctx.program, "uColor");
    const GLint alphaLoc = glGetUniformLocation(ctx.program, "uAlpha");
    const GLint ambientLoc = glGetUniformLocation(ctx.program, "uAmbient");
    if (modelLoc < 0 || colorLoc < 0 || alphaLoc < 0 || ambientLoc < 0) return;

    GLfloat oldModel[16], oldColor[3], oldAlpha = 1.0f, oldAmbient = 0.35f;
    glGetUniformfv(ctx.program, modelLoc, oldModel);
    glGetUniformfv(ctx.program, colorLoc, oldColor);
    glGetUniformfv(ctx.program, alphaLoc, &oldAlpha);
    glGetUniformfv(ctx.program, ambientLoc, &oldAmbient);

    GLboolean oldDepthWrite = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &oldDepthWrite);
    const GLboolean oldBlend = glIsEnabled(GL_BLEND);
    GLint sr = 0, dr = 0, sa = 0, da = 0, er = 0, ea = 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &sr);
    glGetIntegerv(GL_BLEND_DST_RGB, &dr);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &sa);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &da);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &er);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &ea);

    glUseProgram(ctx.program);
    glBindVertexArray(lightVAO);
    const glm::mat4 identity(1.0f);
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(identity));

    // 1) Window panes smoothly blended between warm interior glow and dark glass.
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glUniform1f(alphaLoc, 1.0f);
    const glm::vec3 offWindow = glm::mix(glm::vec3(0.24f, 0.34f, 0.44f), glm::vec3(0.11f, 0.17f, 0.27f), nightFactor);
    const glm::vec3 onWindow(1.0f, 0.70f, 0.25f);
    const glm::vec3 windowColor = glm::mix(offWindow, onWindow, houseLightFactor);
    glUniform1f(ambientLoc, glm::mix(0.16f, 1.0f, houseLightFactor));
    glUniform3fv(colorLoc, 1, glm::value_ptr(windowColor));
    glDrawArrays(GL_TRIANGLES, 0, WindowPaneVertices);

    // 2) Wooden window mullions.
    glUniform1f(ambientLoc, glm::mix(0.28f, 0.14f, nightFactor));
    glUniform3f(colorLoc, 0.24f, 0.14f, 0.08f);
    glDrawArrays(GL_TRIANGLES, WindowPaneVertices, WindowFrameVertices);

    // 3) Additive warm light spill onto the snow in front of the house.
    if (houseLightFactor > 0.01f) {
        const float snowOffset = groundHeight(-0.79f, 1.48f) + 0.03f;
        const glm::mat4 glowModel = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, snowOffset, 0.0f));
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(glowModel));
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
        glDepthMask(GL_FALSE);
        glUniform1f(ambientLoc, 0.65f);
        glUniform3f(colorLoc, 1.0f, 0.56f, 0.16f);

        const float baseIntensity = houseLightFactor * glm::mix(0.11f, 0.44f, nightFactor);
        for (int i = 0; i < GlowRings; ++i) {
            const float r = (i + 0.5f) / GlowRings;
            const float falloff = (1.0f - r) * (1.0f - r);
            glUniform1f(alphaLoc, baseIntensity * falloff);
            glDrawArrays(GL_TRIANGLES, GlowStartVertex + i * RingVertices, RingVertices);
        }
    }

    glDepthMask(oldDepthWrite);
    glBlendFuncSeparate(sr, dr, sa, da);
    glBlendEquationSeparate(er, ea);
    if (oldBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, oldModel);
    glUniform3fv(colorLoc, 1, oldColor);
    glUniform1f(alphaLoc, oldAlpha);
    glUniform1f(ambientLoc, oldAmbient);
    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glUseProgram(static_cast<GLuint>(oldProgram));
}

void renderSnowFlakes(const RenderContext& context, const SceneState& state) {
    if (!snowVAO || particles.empty()) return;
    if (!context.program && !flakeProgram) return;

    std::size_t drawCount = 0;
    for (std::size_t i = 0; i < particles.size(); ++i) {
        const auto& p = particles[i];
        // In first-person village mode, only show airborne flakes expanded over the village.
        if (state.firstPerson && p.state == SnowState::Settled) continue;

        glm::vec3 pos = p.position;
        if (state.firstPerson) {
            pos = glm::vec3(pos.x * 2.4f, pos.y * 1.5f, pos.z * 2.4f + Village::PlazaCenterZ);
        }

        const float speed = glm::length(p.velocity);
        const float shimmer = (1.0f - p.settledBlend) * glm::clamp(0.35f + 0.45f * std::sin(p.tumbleAngle * 2.3f + p.phase) + 0.12f * speed, 0.0f, 1.0f);
        snowVertices[drawCount++] = Vertex{
            pos,
            glm::vec3(p.size, p.settledBlend, shimmer),
            glm::vec2(p.tumbleAngle, p.shapeSeed)
        };
    }

    if (drawCount == 0) return;

    GLint oldProgram = 0, oldVAO = 0, oldVBO = 0;
    GLfloat oldPointSize = 1.0f;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);
    glGetFloatv(GL_POINT_SIZE, &oldPointSize);
    const GLboolean oldProgramPointSize = glIsEnabled(GL_PROGRAM_POINT_SIZE);

    if (flakeProgram && context.view && context.projection) {
        const GLboolean oldBlend = glIsEnabled(GL_BLEND);
        GLboolean oldDepthWrite = GL_TRUE;
        glGetBooleanv(GL_DEPTH_WRITEMASK, &oldDepthWrite);
        GLint sr = 0, dr = 0, sa = 0, da = 0, er = 0, ea = 0;
        glGetIntegerv(GL_BLEND_SRC_RGB, &sr);
        glGetIntegerv(GL_BLEND_DST_RGB, &dr);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &sa);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &da);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &er);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &ea);

        glUseProgram(flakeProgram);
        glUniformMatrix4fv(glGetUniformLocation(flakeProgram, "uView"), 1, GL_FALSE, glm::value_ptr(*context.view));
        glUniformMatrix4fv(glGetUniformLocation(flakeProgram, "uProjection"), 1, GL_FALSE, glm::value_ptr(*context.projection));
        glUniform1f(glGetUniformLocation(flakeProgram, "uNightFactor"), nightFactor);
        glUniform1f(glGetUniformLocation(flakeProgram, "uHouseLight"), houseLightFactor);
        glUniform1i(glGetUniformLocation(flakeProgram, "uFirstPerson"), state.firstPerson ? 1 : 0);

        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glEnable(GL_PROGRAM_POINT_SIZE);

        glBindVertexArray(snowVAO);
        glBindBuffer(GL_ARRAY_BUFFER, snowVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0, drawCount * sizeof(Vertex), snowVertices.data());
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(drawCount));

        glDepthMask(oldDepthWrite);
        glBlendFuncSeparate(sr, dr, sa, da);
        glBlendEquationSeparate(er, ea);
        if (!oldBlend) glDisable(GL_BLEND);
        if (!oldProgramPointSize) glDisable(GL_PROGRAM_POINT_SIZE);
        glBindVertexArray(static_cast<GLuint>(oldVAO));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
        glUseProgram(static_cast<GLuint>(oldProgram));
        return;
    }

    if (!context.program) return;
    glUseProgram(context.program);
    const GLint modelLoc = glGetUniformLocation(context.program, "uModel");
    const GLint colorLoc = glGetUniformLocation(context.program, "uColor");
    const GLint alphaLoc = glGetUniformLocation(context.program, "uAlpha");
    GLfloat oldModel[16], oldColor[3], oldAlpha = 1.0f;
    glGetUniformfv(context.program, modelLoc, oldModel);
    glGetUniformfv(context.program, colorLoc, oldColor);
    glGetUniformfv(context.program, alphaLoc, &oldAlpha);

    const glm::mat4 identity(1.0f);
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(identity));
    glUniform3f(colorLoc, 1.0f, 1.0f, 1.0f);
    glUniform1f(alphaLoc, 1.0f);

    glBindVertexArray(snowVAO);
    glBindBuffer(GL_ARRAY_BUFFER, snowVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, drawCount * sizeof(Vertex), snowVertices.data());
    glDisable(GL_PROGRAM_POINT_SIZE);
    glPointSize(SnowPointSize);
    glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(drawCount));

    glPointSize(oldPointSize);
    if (oldProgramPointSize) glEnable(GL_PROGRAM_POINT_SIZE);
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, oldModel);
    glUniform3fv(colorLoc, 1, oldColor);
    glUniform1f(alphaLoc, oldAlpha);
    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
    glUseProgram(static_cast<GLuint>(oldProgram));
}

void renderDomeGlass(const RenderContext& context, const SceneState& state) {
    if (!state.domeVisible || state.firstPerson) return;
    if (!domeProgram || !domeVAO || !context.view || !context.projection) return;

    GLint oldProgram = 0, oldVAO = 0, oldCullMode = GL_BACK;
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
    glGetIntegerv(GL_CULL_FACE_MODE, &oldCullMode);
    const GLboolean oldCull = glIsEnabled(GL_CULL_FACE);
    const GLboolean oldBlend = glIsEnabled(GL_BLEND);
    GLboolean oldDepthWrite = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &oldDepthWrite);

    GLint sr = 0, dr = 0, sa = 0, da = 0, er = 0, ea = 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &sr);
    glGetIntegerv(GL_BLEND_DST_RGB, &dr);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &sa);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &da);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &er);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &ea);

    glUseProgram(domeProgram);
    // Offset slightly outside main.cpp radius 5.0 hemisphere to prevent z-fighting.
    const glm::mat4 domeModel = glm::scale(glm::mat4(1.0f), glm::vec3(5.02f));
    glUniformMatrix4fv(glGetUniformLocation(domeProgram, "uModel"), 1, GL_FALSE, glm::value_ptr(domeModel));
    glUniformMatrix4fv(glGetUniformLocation(domeProgram, "uView"), 1, GL_FALSE, glm::value_ptr(*context.view));
    glUniformMatrix4fv(glGetUniformLocation(domeProgram, "uProjection"), 1, GL_FALSE, glm::value_ptr(*context.projection));
    glUniform3fv(glGetUniformLocation(domeProgram, "uCameraPos"), 1, glm::value_ptr(context.cameraPosition));
    glUniform1f(glGetUniformLocation(domeProgram, "uDomeAlpha"), state.domeAlpha);
    glUniform1f(glGetUniformLocation(domeProgram, "uNightFactor"), nightFactor);
    glUniform1f(glGetUniformLocation(domeProgram, "uHouseLight"), houseLightFactor);

    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_CULL_FACE);
    glBindVertexArray(domeVAO);

    const GLint passWeightLoc = glGetUniformLocation(domeProgram, "uPassWeight");

    // Geometry::makeHemisphere winds outward faces clockwise (GL_BACK) and inward faces CCW (GL_FRONT).
    // Pass 1: Draw far inner glass wall first (cull near GL_BACK faces).
    glCullFace(GL_BACK);
    glUniform1f(passWeightLoc, 0.55f);
    glDrawArrays(GL_TRIANGLES, 0, domeVertexCount);

    // Pass 2: Draw near outer glass wall second (cull far GL_FRONT faces).
    glCullFace(GL_FRONT);
    glUniform1f(passWeightLoc, 1.0f);
    glDrawArrays(GL_TRIANGLES, 0, domeVertexCount);

    glCullFace(static_cast<GLenum>(oldCullMode));
    if (!oldCull) glDisable(GL_CULL_FACE);
    glDepthMask(oldDepthWrite);
    glBlendFuncSeparate(sr, dr, sa, da);
    glBlendEquationSeparate(er, ea);
    if (!oldBlend) glDisable(GL_BLEND);
    glBindVertexArray(static_cast<GLuint>(oldVAO));
    glUseProgram(static_cast<GLuint>(oldProgram));
}

} // namespace

namespace Wonwoo {

float snowSurfaceDepth() {
    return snowDepth;
}

void initialize(SceneState& state) {
    nightFactor = state.night ? 1.0f : 0.0f;
    houseLightFactor = state.houseLight ? 1.0f : 0.0f;

    initializeHouseLight();
    initializeSurfaces();
    initializeFlakes();
    initializeDomeGlass();
    resetParticles();
    updateWindowTitle(state, 1.0f);
}

void update(SceneState& state, float deltaTime) {
    if (deltaTime <= 0.0f || !std::isfinite(deltaTime)) return;
    const float dt = glm::min(deltaTime, 0.1f);

    // Smooth deltaTime-based day/night and house light interpolation.
    const float targetNight = state.night ? 1.0f : 0.0f;
    nightFactor += (targetNight - nightFactor) * (1.0f - std::exp(-6.0f * dt));
    const float targetLight = state.houseLight ? 1.0f : 0.0f;
    houseLightFactor += (targetLight - houseLightFactor) * (1.0f - std::exp(-8.0f * dt));

    // Shaking works anytime in exterior view so settled snow always lifts & swirls on shake.
    updateShakeInput(deltaTime, dt, !state.firstPerson);
    updateWindowTitle(state, dt);

    // Snow accumulates organically at the exact landing spots of flakes (see depositSnow below).
    // Vigorous shaking erodes deposited snow layers as snow lifts back into suspension.
    if (turbulenceEnergy > 0.35f) {
        const float erode = (turbulenceEnergy - 0.35f) * 1.54f;
        treeSnow = glm::max(0.0f, treeSnow - dt * 0.24f * erode);
        roofSnow = glm::max(0.0f, roofSnow - dt * 0.28f * erode);
        for (auto& row : snowHeights) {
            for (auto& h : row) {
                h = glm::max(0.0f, h - dt * 0.16f * erode);
            }
        }
    }

    // Update maximum snow depth for HarimModule footprint indentation.
    snowDepth = 0.0f;
    for (int z = 0; z < Grid; ++z) {
        for (int x = 0; x < Grid; ++x) {
            snowDepth = glm::max(snowDepth, snowHeights[z][x]);
        }
    }

    // Continuous snowfall wake-up budget when N is ON.
    if (state.snowEnabled) {
        continuousWakeBudget += dt * 260.0f;
    } else {
        continuousWakeBudget = 0.0f;
    }

    const float t = state.timeSeconds;
    const float boundRadius = SnowRadius - 0.02f;
    const float swirlSign = (std::abs(swirlSpeed) > 0.01f) ? (swirlSpeed > 0.0f ? 1.0f : -1.0f) : shakeDirection;
    const float settleBlendRate = 1.0f - std::exp(-10.0f * dt);

    airborneCount = 0;

    for (std::size_t i = 0; i < particles.size(); ++i) {
        auto& p = particles[i];

        if (p.state == SnowState::Settled) {
            p.settledBlend += (1.0f - p.settledBlend) * settleBlendRate;

            // Keep resting flakes flush with any ground/roof/tree snow height changes.
            if (p.surface == SettledSurface::Floor) {
                p.position.y = floorSurfaceY(p.position.x, p.position.z);
            } else if (p.surface == SettledSurface::Roof) {
                const float ry = roofHeight(p.position.x, p.position.z);
                p.position.y = (ry > 0.0f) ? (ry + 0.02f) : floorSurfaceY(p.position.x, p.position.z);
            } else if (p.surface == SettledSurface::Tree) {
                const float ty = treeHeight(p.position.x, p.position.z);
                p.position.y = (ty > 0.0f) ? (ty + 0.02f) : floorSurfaceY(p.position.x, p.position.z);
            }

            // Staggered billowing lift-off: flakes release progressively instead of clumping in one sheet.
            if (turbulenceEnergy > p.liftThreshold) {
                const float excess = glm::clamp((turbulenceEnergy - p.liftThreshold) / (1.0f - p.liftThreshold + 0.05f), 0.0f, 1.0f);
                const float liftProb = glm::min(1.0f, dt * (2.2f + 7.5f * excess));
                if (randomFloat(0.0f, 1.0f) < liftProb) {
                    launchParticleFromRest(p, glm::max(turbulenceEnergy, wallUpdraft), swirlSign);
                    ++airborneCount;
                    continue;
                }
            }

            // Continuous snowfall mode (N ON): gradually wake settled flakes to rain from the top cap.
            if (state.snowEnabled && continuousWakeBudget >= 1.0f) {
                continuousWakeBudget -= 1.0f;
                respawnParticleAtTop(p);
                ++airborneCount;
            }
            continue;
        }

        // --- Airborne particle water-globe fluid simulation ---
        ++airborneCount;
        p.settledBlend += (0.0f - p.settledBlend) * settleBlendRate;

        const float horizR = std::sqrt(p.position.x * p.position.x + p.position.z * p.position.z);
        const float radialRatio = glm::clamp(horizR / SnowRadius, 0.0f, 1.0f);
        const glm::vec2 radial = horizR > 0.04f
            ? glm::vec2(p.position.x / horizR, p.position.z / horizR)
            : glm::vec2(std::cos(p.phase), std::sin(p.phase));
        const glm::vec2 tangent(-radial.y, radial.x);

        // 1) Differential water vortex circulation with centripetal compensation so flakes are NOT flung out to the rim.
        const float particleSwirlScale = 0.55f + 0.85f * p.shapeSeed;
        const float swirlWeight = (0.55f + 0.45f * radialRatio) * particleSwirlScale;
        const float vTan = swirlSpeed * horizR * swirlWeight;
        // Centripetal pull cancels outward Euler drift and gently guides swirling flakes through the center too.
        const float centripetal = glm::min((vTan * vTan) / glm::max(horizR, 0.8f), 4.0f) * 0.55f;
        const float centerReturn = glm::smoothstep(2.4f, 4.6f, horizR) * (0.55f * turbulenceEnergy + 0.35f * std::abs(swirlSpeed));
        glm::vec3 fluidVel(
            tangent.x * vTan - radial.x * (centripetal + centerReturn),
            0.0f,
            tangent.y * vTan - radial.y * (centripetal + centerReturn));

        // 2) Altitude-limited gentle updraft: stops pushing each flake once it reaches its own target height.
        if (wallUpdraft > 0.005f) {
            const float targetY = SnowRadius * p.liftHeight;
            const float heightFade = glm::clamp((targetY - p.position.y) / glm::max(targetY, 0.6f), 0.0f, 1.0f);
            fluidVel.y += wallUpdraft * 1.85f * heightFade;
            const float radialDrift = (std::sin(p.phase + t * 2.2f) - 0.35f * radialRatio) * wallUpdraft * 1.1f;
            fluidVel.x += radial.x * radialDrift;
            fluidVel.z += radial.y * radialDrift;
        }

        // 3) Divergent 3D eddies: blend spatial currents with independent per-particle phase dispersion.
        const float eddyScale = turbulenceEnergy * 1.75f;
        if (eddyScale > 0.01f) {
            const float ex = 0.55f * std::sin(p.position.y * 1.15f + t * 2.1f)
                           + 0.75f * std::sin(p.phase * 1.13f + t * 2.5f);
            const float ey = 0.45f * std::cos(p.position.x * 1.05f - t * 1.8f)
                           + 0.65f * std::cos(p.phase * 0.87f + t * 2.0f);
            const float ez = 0.55f * std::cos(p.position.y * 1.10f - t * 1.9f)
                           + 0.75f * std::cos(p.phase * 1.41f - t * 2.3f);
            fluidVel += glm::vec3(ex, ey, ez) * eddyScale;
        }

        // 4) Gentle slow flutter while descending through calm liquid.
        fluidVel.x += 0.16f * std::sin(p.phase + 1.15f * t + p.position.y * 0.8f);
        fluidVel.z += 0.16f * std::cos(p.phase * 0.73f + 0.95f * t - p.position.y * 0.7f);

        // 5) Fluid drag smoothly damps violent initial shake into slow floating descent.
        const glm::vec3 targetVel = fluidVel + glm::vec3(0.0f, -p.terminalSpeed, 0.0f);
        const float dragBlend = 1.0f - std::exp(-p.drag * dt);
        p.velocity += (targetVel - p.velocity) * dragBlend;

        const glm::vec3 previous = p.position;
        p.position += p.velocity * dt;

        // Tumble rotation speeds up in turbulent eddies and slows while floating gently.
        const float speed = glm::length(p.velocity);
        p.tumbleAngle += dt * (0.45f + 1.35f * speed);

        // Keep airborne flakes outside the cabin walls.
        pushOutsideCabinWalls(p.position, p.velocity);

        // Soft inward cushion rebound off the inner glass dome wall so flakes never flatten/clump on the shell.
        const float distSq = glm::dot(p.position, p.position);
        if (distSq > boundRadius * boundRadius) {
            const glm::vec3 normal = p.position / std::sqrt(distSq);
            p.position = normal * (boundRadius - randomFloat(0.02f, 0.16f));
            const float outward = glm::dot(p.velocity, normal);
            if (outward > 0.0f) {
                p.velocity -= 1.35f * outward * normal;
                p.velocity *= 0.92f;
            }
        }

        // Allow particles to settle only once the strong upward wall surge has eased.
        const bool canSettle = (wallUpdraft < 0.42f) && (p.velocity.y <= 0.15f);

        // Cabin roof landing / settling.
        const float roof = roofHeight(p.position.x, p.position.z);
        if (canSettle && previous.y >= roof && p.position.y <= roof + 0.02f && roof > 0.0f) {
            if (accumulationEnabled) {
                roofSnow = glm::min(VisibleRoofDepth, roofSnow + 0.00035f);
            }
            if (state.snowEnabled) {
                respawnParticleAtTop(p);
            } else {
                p.position.y = roof + 0.02f;
                p.velocity = glm::vec3(0.0f);
                p.state = SnowState::Settled;
                p.surface = SettledSurface::Roof;
            }
            continue;
        }

        // Pine tree branch landing / dusting.
        const float tree = treeHeight(p.position.x, p.position.z);
        if (canSettle && previous.y >= tree && p.position.y <= tree + 0.02f && tree > 0.2f) {
            if (accumulationEnabled) {
                treeSnow = glm::min(1.0f, treeSnow + 0.00075f);
            }
            // A subset of fine flakes visually catches and rests on the pine branches.
            if (!state.snowEnabled && p.shapeSeed < 0.22f) {
                p.position.y = tree + 0.02f;
                p.velocity = glm::vec3(0.0f);
                p.state = SnowState::Settled;
                p.surface = SettledSurface::Tree;
                continue;
            }
        }

        // Ground snowfield settling: accumulate snow directly at the actual landing coordinates.
        const float floorY = floorSurfaceY(p.position.x, p.position.z);
        if (p.position.y <= floorY) {
            if (wallUpdraft >= 0.42f) {
                // During active shake, bounce gently upward off the floor instead of sticking.
                p.position.y = floorY + 0.02f;
                p.velocity.y = std::abs(p.velocity.y) * 0.45f + 1.2f * wallUpdraft;
                continue;
            }
            if (accumulationEnabled) {
                depositSnow(p.position.x, p.position.z);
            }
            if (state.snowEnabled) {
                respawnParticleAtTop(p);
            } else {
                p.position.y = floorY;
                p.velocity = glm::vec3(0.0f);
                p.state = SnowState::Settled;
                p.surface = SettledSurface::Floor;
            }
        }
    }
}

void onKey(SceneState& state, int key, int action) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;

    // Fine-tune glass dome translucency ([ / ]).
    if (key == GLFW_KEY_LEFT_BRACKET) {
        state.domeAlpha = glm::max(0.05f, state.domeAlpha - 0.05f);
        titleTimer = 1.0f;
    }
    if (key == GLFW_KEY_RIGHT_BRACKET) {
        state.domeAlpha = glm::min(0.65f, state.domeAlpha + 0.05f);
        titleTimer = 1.0f;
    }

    if (action != GLFW_PRESS) return;

    // Space key: snow-globe shake impulse (exterior mode only; first-person uses Space to jump).
    if (key == GLFW_KEY_SPACE) {
        triggerSpaceShake(state);
        titleTimer = 1.0f;
    }
    // G key: toggle snow accumulation on/off.
    if (key == GLFW_KEY_G) {
        accumulationEnabled = !accumulationEnabled;
        titleTimer = 1.0f;
    }
    // F6 key: instant full snow accumulation preview.
    if (key == GLFW_KEY_F6) {
        previewSnow();
        titleTimer = 1.0f;
    }
}

void render(const RenderContext& context, const SceneState& state) {
    renderSurfaces(context, state);
    renderHouseLight(context, state);
    renderSnowFlakes(context, state);
    renderDomeGlass(context, state);
}

void reset(SceneState& state) {
    state.snowEnabled = false;
    state.domeAlpha = 0.22f;

    nightFactor = 0.0f;
    houseLightFactor = 1.0f;

    snowDepth = 0.0f;
    for (auto& row : snowHeights) {
        for (auto& h : row) h = 0.0f;
    }
    roofSnow = 0.0f;
    treeSnow = 0.0f;
    accumulationEnabled = true;
    titleTimer = 1.0f;

    resetParticles();
}

} // namespace Wonwoo
