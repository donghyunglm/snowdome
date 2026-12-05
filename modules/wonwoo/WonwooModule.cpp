#include "WonwooModule.h"
#include "harim/HarimModule.h"
#include "Geometry.h"
#include <iostream>
#include <GL/glm/gtc/type_ptr.hpp>
#include <cmath>
#include <GL/glfw3.h>
#include <cstddef>
#include <random>
#include <vector>
#include <string>

namespace {
    // 2:    +   .  : y-up,   5.
    constexpr std::size_t SnowCount = 500;
    constexpr float DepositScale = 1200.0f / static_cast<float>(SnowCount);
    constexpr float SnowRadius = 4.8f;
    constexpr float SpawnDiskRadius = 4.4f;
    constexpr float GroundY = 0.06f;  //   
    constexpr float SnowPointSize = 12.0f;
    constexpr unsigned int SnowSeed = 2026;

    struct SnowParticle {
        glm::vec3 position;
        float fallSpeed;
        glm::vec3 drift{ 0.0f }; //    
    };

    std::vector<SnowParticle> particles;
    std::vector<Vertex> snowVertices; //  3 + 3 + UV2 
    std::mt19937 randomEngine(SnowSeed);
    GLuint snowVAO = 0;
    GLuint snowVBO = 0;

    //     GLFW     .
    bool rightWasDown = false;
    double previousMouseX = 0.0;
    float shakeStrength = 0.0f;
    float shakeDirection = 0.0f;

    void resetShake() {
        rightWasDown = false;
        previousMouseX = 0.0;
        shakeStrength = 0.0f;
        shakeDirection = 0.0f;
    }

    void updateShakeInput(float elapsed, float dt, bool enabled) {
        GLFWwindow* window = glfwGetCurrentContext();
        if (!window || !enabled || !glfwGetWindowAttrib(window, GLFW_FOCUSED)) {
            resetShake();
            return;
        }
        double x = 0.0, y = 0.0;
        glfwGetCursorPos(window, &x, &y);
        const bool down = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        float target = 0.0f;
        if (down && rightWasDown) {
            // /:       .
            const float speed = static_cast<float>((x - previousMouseX) / elapsed);
            target = glm::clamp((std::abs(speed) - 40.0f) / 350.0f, 0.0f, 1.0f);
            if (target > 0.0f) shakeDirection = speed > 0.0f ? 1.0f : -1.0f;
        }
        previousMouseX = x;
        rightWasDown = down;
        //    .
        const float rate = target > shakeStrength ? 20.0f : 0.85f;
        shakeStrength += (target - shakeStrength) * (1.0f - std::exp(-rate * dt));
    }


    float randomFloat(float low, float high) {
        return std::uniform_real_distribution<float>(low, high)(randomEngine);
    }

    //      .
    SnowParticle initialParticle() {
        glm::vec3 p;
        do {
            p = glm::vec3(randomFloat(-SnowRadius, SnowRadius),
                randomFloat(GroundY, SnowRadius),
                randomFloat(-SnowRadius, SnowRadius));
        } while (glm::dot(p, p) > SnowRadius * SnowRadius);
        return { p, randomFloat(0.22f, 0.60f) };
    }

    //         .
    void respawn(SnowParticle& particle) {
        float x, z;
        do {
            x = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
            z = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
        } while (x * x + z * z > SpawnDiskRadius * SpawnDiskRadius);
        float y = std::sqrt(SnowRadius * SnowRadius - x * x - z * z) - 0.05f;
        particle.position = glm::vec3(x, y, z);
        particle.fallSpeed = randomFloat(0.22f, 0.60f);
        particle.drift = glm::vec3(0.0f);
    }


    // 3:     /  .
    // main.cpp      .
    float snowDepth = 0.0f; // retained for existing lighting interface
    constexpr int Grid = 81;
    constexpr float FloorHalf = 4.7f;
    constexpr float FloorY = -.045f;
    constexpr float Cell = 2 * FloorHalf / (Grid - 1);
    float heights[Grid][Grid] = {};
    float roofSnow = 0.0f;
    float treeSnow = 0.0f;
    constexpr float TreeX = 1.55f, TreeZ = -.5f;
    constexpr float TreeY[3] = { 1.05f, 1.65f, 2.15f };
    constexpr float TreeR[3] = { 1.15f, .9f, .62f };
    constexpr float TreeH[3] = { 1.4f, 1.25f, 1.05f };
    float treeHeight(float x, float z) {
        float r = std::sqrt((x - TreeX) * (x - TreeX) + (z - TreeZ) * (z - TreeZ));
        float h = -100.f;
        for (int k = 0;k < 3;++k) if (r <= TreeR[k])
            h = glm::max(h, TreeY[k] + TreeH[k] * (.5f - r / TreeR[k]));
        return h;
    }
    bool snowMeshDirty = true;
    GLuint flakeProgram = 0;
    float liftBudget = 0.0f;
    float titleTimer = 1.0f;
    constexpr float VisibleMaxDepth = .42f;
    constexpr float VisibleRoofDepth = .38f;
    // A broad, uneven snow bank, in addition to individual landing deposits.
    void growVisibleSnow(float dt) {
        for (int z = 0; z < Grid; ++z) for (int x = 0; x < Grid; ++x) {
            float wx = x * Cell - FloorHalf, wz = z * Cell - FloorHalf;
            if (wx * wx + wz * wz > 4.55f * 4.55f || (std::abs(wx + .8f) < .95f && std::abs(wz) < .85f)) continue;
            float mound = .5f + .5f * std::sin(wx * 2.4f) * std::cos(wz * 2.1f);
            float cap = .08f + .30f * mound * mound;
            float& h = heights[z][x];
            if (h < cap) h = glm::min(cap, h + dt * (.002f + .006f * mound));
        }
        roofSnow = glm::min(VisibleRoofDepth, roofSnow + .006f * dt);
        treeSnow = glm::min(1.f, treeSnow + .035f * dt);
        snowMeshDirty = true;
    }
    void previewSnow() {
        for (auto& row : heights) for (auto& h : row) h = 0.f;
        roofSnow = 0.f;
        growVisibleSnow(100.f);
        roofSnow = VisibleRoofDepth;
        treeSnow = 1.f;
    }
    void updateWindowTitle(const SceneState& state, bool enabled, float dt) {
        titleTimer += dt;
        if (titleTimer < .25f) return;
        titleTimer = 0.f;
        if (auto* w = glfwGetCurrentContext()) {
            std::string title = "SnowDome | SNOW V9 | N: ";
            title += state.snowEnabled ? "ON" : "OFF";
            title += enabled ? " | G: ON" : " | G: OFF";
            title += " | Roof: " + std::to_string(int(100 * roofSnow / VisibleRoofDepth)) + "%";
            title += " | F6: Preview";
            glfwSetWindowTitle(w, title.c_str());
        }
    }
    int gridIndex(float x) { return glm::clamp(int(std::floor((x + FloorHalf) / Cell + .5f)), 0, Grid - 1); }
    float groundHeight(float x, float z) { return heights[gridIndex(z)][gridIndex(x)]; }
    void deposit(float x, float z) {
        if (std::abs(x + .8f) < .85f && std::abs(z) < .725f) return;
        int ix = gridIndex(x), iz = gridIndex(z);
        for (int j = -5;j <= 5;++j) for (int i = -5;i <= 5;++i) {
            int a = ix + i, b = iz + j;
            if (a < 0 || a >= Grid || b < 0 || b >= Grid) continue;
            float wx = a * Cell - FloorHalf, wz = b * Cell - FloorHalf;
            if (wx * wx + wz * wz > FloorHalf * FloorHalf) continue;
            if (std::abs(wx + .8f) < .85f && std::abs(wz) < .725f) continue;
            heights[b][a] = glm::min(VisibleMaxDepth, heights[b][a] + .003f * DepositScale * std::exp(-.13f * (i * i + j * j)));
        }
        snowMeshDirty = true;
    }
    float roofHeight(float x, float z) {
        const float thickness = glm::max(0.f, roofSnow - .16f) * VisibleRoofDepth / (VisibleRoofDepth - .16f);
        const float rx = 1.35f + thickness * .65f, rz = 1.3f + thickness * .65f;
        const float q = std::sqrt((x + .8f) * (x + .8f) / (rx * rx) + z * z / (rz * rz));
        return q <= 1.f ? 1.875f - .85f * q + thickness * (1.f - q) : -100.f;
    }

    GLuint lightVAO = 0, lightVBO = 0;
    constexpr int GlowRings = 24;
    constexpr int GlowSegments = 48;
    constexpr int RingVertices = GlowSegments * 6;

    void initializeHouseLight() {
        if (lightVAO) return;
        std::vector<Vertex> vertices;
        auto add = [&](glm::vec3 p, glm::vec3 n) {
            vertices.push_back(Vertex{ p, n, glm::vec2(0.0f) });
            };
        //    z=0.77    z-fighting .
        for (float x : {-1.28f, -0.3f}) {
            const glm::vec3 a(x - .15f, .53f, .772f), b(x + .15f, .53f, .772f);
            const glm::vec3 c(x + .15f, .83f, .772f), d(x - .15f, .83f, .772f);
            const glm::vec3 n(0, 0, 1);
            for (auto p : { a,b,c,a,c,d }) add(p, n);
        }
        //   y=-0.045.      .
        auto point = [](float r, float a) {
            return glm::vec3(-.79f + 1.25f * r * std::cos(a), -.042f,
                1.45f + .70f * r * std::sin(a));
            };
        for (int i = 0; i < GlowRings; ++i) {
            float r0 = float(i) / GlowRings, r1 = float(i + 1) / GlowRings;
            for (int j = 0; j < GlowSegments; ++j) {
                float a = 6.2831853f * j / GlowSegments, b = 6.2831853f * (j + 1) / GlowSegments;
                auto p0 = point(r0, a), p1 = point(r0, b), p2 = point(r1, b), p3 = point(r1, a);
                for (auto p : { p0,p1,p2,p0,p2,p3 }) add(p, glm::vec3(0, 1, 0));
            }
        }
        GLint oldVAO = 0, oldVBO = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);
        glGenVertexArrays(1, &lightVAO); glGenBuffers(1, &lightVBO);
        glBindVertexArray(lightVAO); glBindBuffer(GL_ARRAY_BUFFER, lightVBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
        glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnableVertexAttribArray(2);
        glBindVertexArray(static_cast<GLuint>(oldVAO)); glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
    }

    void renderHouseLight(const RenderContext& ctx, const SceneState& state) {
        if (!ctx.program || !lightVAO) return;
        GLint oldProgram = 0, oldVAO = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
        const GLint model = glGetUniformLocation(ctx.program, "uModel"), color = glGetUniformLocation(ctx.program, "uColor"),
            alpha = glGetUniformLocation(ctx.program, "uAlpha"), ambient = glGetUniformLocation(ctx.program, "uAmbient");
        if (model < 0 || color < 0 || alpha < 0 || ambient < 0) return;
        GLfloat oldModel[16], oldColor[3], oldAlpha, oldAmbient;
        glGetUniformfv(ctx.program, model, oldModel); glGetUniformfv(ctx.program, color, oldColor);
        glGetUniformfv(ctx.program, alpha, &oldAlpha); glGetUniformfv(ctx.program, ambient, &oldAmbient);
        GLboolean depthWrite; glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
        const GLboolean blend = glIsEnabled(GL_BLEND);
        GLint sr, dr, sa, da, er, ea;
        glGetIntegerv(GL_BLEND_SRC_RGB, &sr); glGetIntegerv(GL_BLEND_DST_RGB, &dr);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &sa); glGetIntegerv(GL_BLEND_DST_ALPHA, &da);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &er); glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &ea);
        glUseProgram(ctx.program); glBindVertexArray(lightVAO);
        const glm::mat4 identity(1.0f);
        glUniformMatrix4fv(model, 1, GL_FALSE, glm::value_ptr(identity));
        //     L   .
        glDisable(GL_BLEND); glDepthMask(GL_TRUE); glUniform1f(alpha, 1.0f);
        glUniform1f(ambient, state.houseLight ? 1.0f : .12f);
        if (state.houseLight) glUniform3f(color, 1.0f, .66f, .22f);
        else glUniform3f(color, .15f, .23f, .32f);
        glDrawArrays(GL_TRIANGLES, 0, 12);
        //          .
        if (state.houseLight) {
            const glm::mat4 glowModel = glm::translate(glm::mat4(1.0f), glm::vec3(0, groundHeight(-.79f, 1.45f) + .025f, 0));
            glUniformMatrix4fv(model, 1, GL_FALSE, glm::value_ptr(glowModel));
            glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
            glDepthMask(GL_FALSE); glUniform1f(ambient, .65f);
            glUniform3f(color, 1.0f, .55f, .15f);
            for (int i = 0;i < GlowRings;++i) {
                float r = (i + .5f) / GlowRings;
                glUniform1f(alpha, (state.night ? .48f : .13f) * (1 - r) * (1 - r));
                glDrawArrays(GL_TRIANGLES, 12 + i * RingVertices, RingVertices);
            }
        }
        glDepthMask(depthWrite); glBlendFuncSeparate(sr, dr, sa, da); glBlendEquationSeparate(er, ea);
        if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        glUniformMatrix4fv(model, 1, GL_FALSE, oldModel); glUniform3fv(color, 1, oldColor);
        glUniform1f(alpha, oldAlpha); glUniform1f(ambient, oldAmbient);
        glBindVertexArray(static_cast<GLuint>(oldVAO)); glUseProgram(static_cast<GLuint>(oldProgram));
    }

    // Module-local textured surfaces: no changes to shared GLSL or Vertex.
    GLuint surfaceProgram = 0, surfaceVAO[3] = {}, surfaceVBO[3] = {}, surfaceTex[3] = {}, trailVBO = 0;
    GLsizei surfaceCount[3] = {};
    constexpr int GroundGrid = 200;
    std::vector<Vertex> groundVertices;
    bool accumulation = true;
    constexpr float MaxSnowDepth = .30f;
    GLuint compileSurface(GLenum type, const char* source) {
        GLuint s = glCreateShader(type); glShaderSource(s, 1, &source, nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[2048] = {};glGetShaderInfoLog(s, 2048, nullptr, log);std::cerr << log << '\n';glDeleteShader(s);return 0; } return s;
    }
    void initializeSurfaces() {
        if (surfaceProgram) return;
        const char* vs = R"GLSL(#version 330 core
layout(location=0) in vec3 p; layout(location=1) in vec3 n; layout(location=2) in vec2 uv; layout(location=3) in float trail;
uniform mat4 model,view,projection; out vec3 world,N; out vec2 texUV; out float trailAmount;
void main(){vec4 w=model*vec4(p,1);world=w.xyz;N=mat3(transpose(inverse(model)))*n;texUV=uv;trailAmount=trail;gl_Position=projection*view*w;}
)GLSL";
        const char* fs = R"GLSL(#version 330 core

in vec3 world,N; in vec2 texUV; in float trailAmount; out vec4 color;
uniform sampler2D tex; uniform int night, lamp, kind; uniform float depth, roofCover, treeCover;
void main(){
 vec3 normal=normalize(N); vec3 base=texture(tex,texUV).rgb;
 if(kind==2 && depth>0.0) base=mix(base,vec3(.98,.99,1),clamp(depth/.045,0,1)*.6);
 if(kind==2 && trailAmount>0.0) base=mix(base,vec3(.56,.70,.79),clamp(trailAmount*.78,0,.72));
 if(kind==1 || kind==3) {
  float pattern=.50+.22*sin(world.x*17.0+sin(world.z*13.0))+.20*cos(world.z*19.0+world.x*5.0);
  float cover=smoothstep(pattern-.24,pattern+.24,roofCover*1.5-.25);
  base=mix(base,vec3(1.0),cover);
 }
 if(kind==4) {
  float a=atan(world.z+.5,world.x-1.55);
  float edge=.48+.16*sin(a*7.0+world.y*4.0)+.10*cos(a*13.0-world.y*7.0);
  float grain=.06*sin(world.x*39.0+world.y*23.0)*cos(world.z*35.0);
  float threshold=clamp(edge+grain-.20*texUV.y,.12,.85);
  float cover=smoothstep(threshold-.08,threshold+.08,treeCover*.54);
  if(cover<.015) discard;
  base=mix(vec3(.10,.36,.20),vec3(.96,.98,1.0),cover);
 }
 if(kind==2) {
  float h=max(world.y+0.025,0.0);
  float cover=smoothstep(.005,.09,h);
  base=mix(base*vec3(.49,.62,.77),vec3(1.0),cover);
 }

 vec3 light=night!=0?vec3(.20,.28,.48):vec3(.40,.43,.46);
 light+=(night!=0?vec3(.18,.22,.36):vec3(.85,.81,.72))*max(dot(normal,normalize(vec3(.4,1,.3))),0.0);
 if(lamp!=0){for(int i=0;i<2;i++){vec3 d=vec3(i==0?-1.28:-.3,.68,.82)-world;float r=length(d);light+=vec3(1,.53,.15)*max(dot(normal,d/max(r,.001)),0.0)/(1+3*r*r)*(night!=0?1.6:.65);}}
 color=vec4(base*light,1);
 
}
)GLSL";
        GLuint v = compileSurface(GL_VERTEX_SHADER, vs), f = compileSurface(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) { if (v)glDeleteShader(v);if (f)glDeleteShader(f);return; }
        GLuint prog = glCreateProgram();glAttachShader(prog, v);glAttachShader(prog, f);glLinkProgram(prog);glDeleteShader(v);glDeleteShader(f);
        GLint ok = 0;glGetProgramiv(prog, GL_LINK_STATUS, &ok);if (!ok) { char log[2048] = {};glGetProgramInfoLog(prog, 2048, nullptr, log);std::cerr << log << '\n';glDeleteProgram(prog);return; }surfaceProgram = prog;
        GLint vao = 0, vbo = 0, active = 0, tex = 0, unpack = 0;glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &vbo);glGetIntegerv(GL_ACTIVE_TEXTURE, &active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack);glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        std::vector<Vertex> meshes[3] = { Geometry::makeBox(),Geometry::makeCone(),{} };
        // Build a radial disk instead of a square grid so the snowy town has a clean round edge.
        constexpr int RadialSteps = GroundGrid / 2;
        constexpr int AngularSteps = GroundGrid * 2;
        auto groundPoint = [](int ring, int segment) {
            const float angle = 6.2831853f * segment / AngularSteps;
            const float radius = .5f * ring / RadialSteps;
            const float x = radius * std::cos(angle), z = radius * std::sin(angle);
            return Vertex{{x,0,z},{0,1,0},{x+.5f,z+.5f}};
        };
        const Vertex diskCenter{{0,0,0},{0,1,0},{.5f,.5f}};
        for (int i=0;i<AngularSteps;++i)
            meshes[2].insert(meshes[2].end(), {diskCenter,groundPoint(1,i+1),groundPoint(1,i)});
        for (int ring=1;ring<RadialSteps;++ring) for (int i=0;i<AngularSteps;++i) {
            const Vertex a=groundPoint(ring,i), b=groundPoint(ring,i+1);
            const Vertex c=groundPoint(ring+1,i+1), d=groundPoint(ring+1,i);
            meshes[2].insert(meshes[2].end(), {a,b,c,a,c,d});
        }
        groundVertices = meshes[2];
        glGenVertexArrays(3, surfaceVAO);glGenBuffers(3, surfaceVBO);glGenTextures(3, surfaceTex);
        glGenBuffers(1, &trailVBO);
        glBindVertexArray(surfaceVAO[2]);
        glBindBuffer(GL_ARRAY_BUFFER, trailVBO);
        glBufferData(GL_ARRAY_BUFFER, groundVertices.size() * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(float), nullptr);
        glEnableVertexAttribArray(3);
        std::mt19937 rng(781);std::uniform_int_distribution<int> noise(-12, 12);
        constexpr int S = 128;
        for (int k = 0;k < 3;++k) {
            surfaceCount[k] = static_cast<GLsizei>(meshes[k].size());glBindVertexArray(surfaceVAO[k]);glBindBuffer(GL_ARRAY_BUFFER, surfaceVBO[k]);glBufferData(GL_ARRAY_BUFFER, meshes[k].size() * sizeof(Vertex), meshes[k].data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));glEnableVertexAttribArray(1);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));glEnableVertexAttribArray(2);
            std::vector<unsigned char> pixels(S * S * 3);
            for (int y = 0;y < S;++y)for (int x = 0;x < S;++x) {
                int r, g, bv;int q = noise(rng);
                if (k == 0) { bool seam = x % 16 < 2;r = seam ? 85 : 160;g = seam ? 42 : 91;bv = seam ? 24 : 53;q += int(8 * std::sin(y * .35 + x * .7)); }
                else if (k == 1) { bool seam = y % 16 < 2 || (x + (y / 16 % 2) * 8) % 16 < 2;r = seam ? 57 : 104;g = seam ? 31 : 54;bv = seam ? 27 : 43; }
                else { r = 224;g = 235;bv = 245;q /= 2; }
                int idx = (y * S + x) * 3;pixels[idx] = static_cast<unsigned char>(glm::clamp(r + q, 0, 255));pixels[idx + 1] = static_cast<unsigned char>(glm::clamp(g + q, 0, 255));pixels[idx + 2] = static_cast<unsigned char>(glm::clamp(bv + q, 0, 255));
            }
            glBindTexture(GL_TEXTURE_2D, surfaceTex[k]);glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);glGenerateMipmap(GL_TEXTURE_2D);
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, unpack);glBindTexture(GL_TEXTURE_2D, tex);glActiveTexture(active);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER, vbo);
    }
    void rebuildGround() {
        if (!snowMeshDirty || !surfaceVBO[2]) return;
        std::vector<Vertex> mesh;
        mesh.reserve((Grid - 1) * (Grid - 1) * 6);
        auto v = [](int x, int z) {
            float h = heights[z][x];
            float dx = (heights[z][glm::min(x + 1, Grid - 1)] - heights[z][glm::max(x - 1, 0)]) / (2 * Cell);
            float dz = (heights[glm::min(z + 1, Grid - 1)][x] - heights[glm::max(z - 1, 0)][x]) / (2 * Cell);
            return Vertex{ glm::vec3(float(x) / (Grid - 1) - .5f,h + .022f,float(z) / (Grid - 1) - .5f),
                glm::normalize(glm::vec3(-dx * 9.4f,1,-dz * 9.4f)),glm::vec2(float(x) / (Grid - 1),float(z) / (Grid - 1)) };
            };
        for (int z = 0;z < Grid - 1;++z) for (int x = 0;x < Grid - 1;++x) {
            auto a = v(x, z), b = v(x, z + 1), c = v(x + 1, z + 1), d = v(x + 1, z);
            for (auto q : { a,b,c,a,c,d }) mesh.push_back(q);
        }
        GLint old = 0; glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &old);
        glBindBuffer(GL_ARRAY_BUFFER, surfaceVBO[2]);
        glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(Vertex), mesh.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, old); surfaceCount[2] = static_cast<GLsizei>(mesh.size());
        snowMeshDirty = false;
    }
    void initializeFlakes() {
        if (flakeProgram) return;
        const char* vs = R"GLSL(#version 330 core
layout(location=0) in vec3 p; layout(location=2) in vec2 data;
uniform mat4 view,projection; out float angle; out float opacity;
void main(){vec4 q=view*vec4(p,1);gl_Position=projection*q;gl_PointSize=clamp(data.x*45.0/max(1.0,-q.z),12.0,30.0);angle=data.y;opacity=.82+.16*sin(data.y*0.37);}
)GLSL";
        const char* fs = R"GLSL(#version 330 core
in float angle; in float opacity; out vec4 color;
void main(){vec2 p=gl_PointCoord*2.0-1.0;float r=length(p);float a=atan(p.y,p.x)+angle;float arms=pow(abs(cos(a*3.0)),2.0);float shape=max(1.0-smoothstep(.12,.32,r),arms*(1.0-smoothstep(.65,1.0,r)));float alpha=shape*opacity;if(alpha<.03)discard;color=vec4(.93,.97,1.0,alpha);}
)GLSL";
        GLuint v = compileSurface(GL_VERTEX_SHADER, vs), f = compileSurface(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) { if (v)glDeleteShader(v);if (f)glDeleteShader(f);return; }
        GLuint p = glCreateProgram();glAttachShader(p, v);glAttachShader(p, f);glLinkProgram(p);glDeleteShader(v);glDeleteShader(f);
        GLint ok = 0;glGetProgramiv(p, GL_LINK_STATUS, &ok);if (ok)flakeProgram = p;else { char log[2048] = {}; glGetProgramInfoLog(p, 2048, nullptr, log); std::cerr << "[Snow V2] flake link: " << log << std::endl; glDeleteProgram(p); }
    }
    void renderSurfaces(const RenderContext& ctx, const SceneState& state) {
        if (!surfaceProgram || !ctx.view || !ctx.projection)return;
        GLint prog = 0, vao = 0, active = 0, tex = 0;glGetIntegerv(GL_CURRENT_PROGRAM, &prog);glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);glGetIntegerv(GL_ACTIVE_TEXTURE, &active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
        GLboolean offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);GLfloat factor = 0, units = 0;glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS, &units);glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1, -2);
        glUseProgram(surfaceProgram);auto loc = [](const char* n) {return glGetUniformLocation(surfaceProgram, n);};
        glUniformMatrix4fv(loc("view"), 1, GL_FALSE, glm::value_ptr(*ctx.view));glUniformMatrix4fv(loc("projection"), 1, GL_FALSE, glm::value_ptr(*ctx.projection));glUniform1i(loc("tex"), 0);glUniform1i(loc("night"), state.night);glUniform1i(loc("lamp"), state.houseLight);glUniform1f(loc("depth"), snowDepth);

        glUniform1f(loc("roofCover"), glm::clamp(roofSnow / .16f, 0.f, 1.f));
        // Compute each grid point once, then share heights and normals between triangles.
        constexpr int side = GroundGrid + 1;
        const float groundWidth = state.firstPerson ? 26.4f : 9.4f;
        const float cell = groundWidth / GroundGrid;
        std::vector<float> heights(side * side);
        std::vector<float> trailGrid(side * side);
        for (int z = 0; z < side; ++z) for (int x = 0; x < side; ++x) {
            const glm::vec2 point(-groundWidth * .5f + x * cell, -groundWidth * .5f + z * cell);
            const float accumulated = std::abs(point.x) <= FloorHalf && std::abs(point.y) <= FloorHalf
                ? groundHeight(point.x, point.y) : 0.0f;
            heights[z * side + x] = Harim::snowIndentation(point, snowDepth) - accumulated;
            trailGrid[z * side + x] = Harim::snowTrailAmount(point);
        }
        std::vector<float> trailVertices(groundVertices.size());
        for (auto& vertex : groundVertices) {
            const int x = glm::clamp(int(vertex.uv.x * GroundGrid + .5f), 0, GroundGrid);
            const int z = glm::clamp(int(vertex.uv.y * GroundGrid + .5f), 0, GroundGrid);
            const int xl = glm::max(0, x-1), xr = glm::min(GroundGrid, x+1);
            const int zl = glm::max(0, z-1), zr = glm::min(GroundGrid, z+1);
            const float dx = (heights[z * side + xr] - heights[z * side + xl]) / ((xr-xl) * cell);
            const float dz = (heights[zr * side + x] - heights[zl * side + x]) / ((zr-zl) * cell);
            vertex.position.y = -heights[z * side + x];
            vertex.normal = glm::normalize(glm::vec3(dx * groundWidth, 1.0f, dz * groundWidth));
        }
        for (size_t i = 0; i < groundVertices.size(); ++i) {
            const int x = glm::clamp(int(groundVertices[i].uv.x * GroundGrid + .5f), 0, GroundGrid);
            const int z = glm::clamp(int(groundVertices[i].uv.y * GroundGrid + .5f), 0, GroundGrid);
            trailVertices[i] = trailGrid[z * side + x];
        }
        GLint oldBuffer = 0; glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, surfaceVBO[2]);
        glBufferSubData(GL_ARRAY_BUFFER, 0, groundVertices.size() * sizeof(Vertex), groundVertices.data());
        glBindBuffer(GL_ARRAY_BUFFER, trailVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0, trailVertices.size() * sizeof(float), trailVertices.data());
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldBuffer));
        const glm::vec3 positions[3] = { { -.8f,.55f,0 },{ -.8f,1.45f,0 },{ 0,-.045f,0 } };
        const glm::vec3 scales[3] = { { 1.7f,1.1f,1.45f },{ 1.35f,.85f,1.3f },{ groundWidth,1,groundWidth } };
        for (int k = 0;k < 3;++k) {
            if (state.firstPerson && k < 2) continue;
            glm::mat4 m = glm::scale(glm::translate(glm::mat4(1), positions[k]), scales[k]);glUniformMatrix4fv(loc("model"), 1, GL_FALSE, glm::value_ptr(m));glUniform1i(loc("kind"), k);glBindTexture(GL_TEXTURE_2D, surfaceTex[k]);glBindVertexArray(surfaceVAO[k]);glDrawArrays(GL_TRIANGLES, 0, surfaceCount[k]);
        }
        if (!state.firstPerson) {
        if (roofSnow > .16f) {
            const float thickness = (roofSnow - .16f) * VisibleRoofDepth / (VisibleRoofDepth - .16f);
            glBindTexture(GL_TEXTURE_2D, surfaceTex[1]);
            glm::mat4 m = glm::scale(glm::translate(glm::mat4(1), glm::vec3(-.8f, 1.45f + thickness * .5f, 0)), glm::vec3(1.35f + thickness * .65f, .85f + thickness, 1.3f + thickness * .65f));
            glUniformMatrix4fv(loc("model"), 1, GL_FALSE, glm::value_ptr(m));glUniform1i(loc("kind"), 3);glBindVertexArray(surfaceVAO[1]);glDrawArrays(GL_TRIANGLES, 0, surfaceCount[1]);
        }
        if (treeSnow > .001f) {
            glUniform1f(loc("treeCover"), treeSnow);
            glUniform1i(loc("kind"), 4);
            glBindTexture(GL_TEXTURE_2D, surfaceTex[1]);
            glBindVertexArray(surfaceVAO[1]);
            for (int k = 0;k < 3;++k) {
                float puff = .025f * treeSnow;
                glm::mat4 m = glm::scale(glm::translate(glm::mat4(1), glm::vec3(TreeX, TreeY[k] + puff * .5f, TreeZ)), glm::vec3(TreeR[k] + puff, TreeH[k] + puff, TreeR[k] + puff));
                glUniformMatrix4fv(loc("model"), 1, GL_FALSE, glm::value_ptr(m));
                glDrawArrays(GL_TRIANGLES, 0, surfaceCount[1]);
            }

        }
        }
        glPolygonOffset(factor, units);if (!offset)glDisable(GL_POLYGON_OFFSET_FILL);glBindTexture(GL_TEXTURE_2D, tex);glActiveTexture(active);glBindVertexArray(vao);glUseProgram(prog);
    }

    void resetParticles() {
        resetShake();
        randomEngine.seed(SnowSeed);
        particles.resize(SnowCount);
        snowVertices.resize(SnowCount);
        for (auto& p : particles) p = initialParticle();
    }
}

namespace Wonwoo {
    float snowSurfaceDepth() { return snowDepth; }

    void initialize(SceneState& state) {
        updateWindowTitle(state, accumulation, 1.f);
        std::cout << "[Wonwoo Snow V7] 500 flakes / accumulation ON / F6 preview\n";
        initializeHouseLight();
        initializeSurfaces();
        initializeFlakes();
        if (!surfaceProgram || !flakeProgram) {
            std::cerr << "[Snow V5] shader setup failed: surface=" << surfaceProgram << " flakes=" << flakeProgram << std::endl;
        }
        resetParticles();
        if (snowVAO != 0) return;

        //   VAO/VBO  .
        GLint oldVAO = 0, oldVBO = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);

        glGenVertexArrays(1, &snowVAO);
        glGenBuffers(1, &snowVBO);
        glBindVertexArray(snowVAO);
        glBindBuffer(GL_ARRAY_BUFFER, snowVBO);
        //      GL_DYNAMIC_DRAW .
        glBufferData(GL_ARRAY_BUFFER, SnowCount * sizeof(Vertex), nullptr, GL_DYNAMIC_DRAW);

        //  scene.vert layout(location=0/1/2) .
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
            reinterpret_cast<void*>(offsetof(Vertex, position)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
            reinterpret_cast<void*>(offsetof(Vertex, normal)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
            reinterpret_cast<void*>(offsetof(Vertex, uv)));
        glEnableVertexAttribArray(2);

        glBindVertexArray(static_cast<GLuint>(oldVAO));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
    }

    void update(SceneState& state, float deltaTime) {
        if (deltaTime <= 0.0f || !std::isfinite(deltaTime)) return;
        const float dt = glm::min(deltaTime, 0.1f);
        updateShakeInput(deltaTime, dt, state.snowEnabled);
        updateWindowTitle(state, accumulation, dt);
        if (!state.snowEnabled) {
            for (auto& p : particles) p.drift = glm::vec3(0.0f);
            return;
        }
        if (accumulation && shakeStrength < .25f) growVisibleSnow(dt);
        if (shakeStrength > .25f) {
            treeSnow = glm::max(0.f, treeSnow - dt * .22f * shakeStrength);
            // Remove a visible portion of the deposited layer while lifting particles.
            for (auto& row : heights) for (auto& h : row) h = glm::max(0.f, h - dt * .16f * shakeStrength);
            snowMeshDirty = true;
            liftBudget += dt * 650.f * shakeStrength;
            while (liftBudget >= 1.f) {
                liftBudget -= 1.f;
                int x = int(randomFloat(0, Grid - 1)), z = int(randomFloat(0, Grid - 1));
                // Search nearby random cells for deposited snow.
                for (int attempt = 0;attempt < 12 && heights[z][x] < .005f;++attempt) { x = int(randomFloat(0, Grid - 1));z = int(randomFloat(0, Grid - 1)); }
                if (heights[z][x] < .005f) continue;
                auto& p = particles[static_cast<std::size_t>(randomFloat(0, float(particles.size()))) % particles.size()];
                p.position = glm::vec3(x * Cell - FloorHalf, glm::max(GroundY, FloorY + heights[z][x]) + .08f, z * Cell - FloorHalf);
                p.drift = glm::vec3(4.f * shakeDirection, 5.f, randomFloat(-3, 3));
                for (int dz = -2;dz <= 2;++dz) for (int dx = -2;dx <= 2;++dx) {
                    int a = x + dx, b = z + dz;
                    if (a < 0 || a >= Grid || b < 0 || b >= Grid) continue;
                    heights[b][a] = glm::max(0.f, heights[b][a] - .075f * std::exp(-.35f * (dx * dx + dz * dz)));
                }
                snowMeshDirty = true;
            }
            if (roofSnow > .01f) {
                const float oldRoof = roofSnow;
                roofSnow = glm::max(0.f, roofSnow - dt * .30f * shakeStrength);
                if (roofSnow < oldRoof && !particles.empty() && randomFloat(0.f, 1.f) < glm::min(1.f, dt * 35.f)) {
                    float a = randomFloat(0.f, 6.2831853f), r = randomFloat(.15f, .85f);
                    float x = -.8f + 1.35f * r * std::cos(a), z = 1.3f * r * std::sin(a);
                    auto& p = particles[static_cast<std::size_t>(randomFloat(0.f, float(particles.size()))) % particles.size()];
                    p.position = glm::vec3(x, roofHeight(x, z) + .06f, z);
                    p.drift = glm::vec3(5.f * shakeDirection, 6.f, randomFloat(-3.f, 3.f));
                }
            }
        }
        else liftBudget = 0.f;
        snowDepth = 0.f;
        for (int z = 0;z < Grid;++z)for (int x = 0;x < Grid;++x)snowDepth = glm::max(snowDepth, heights[z][x]);
        const float blend = 1.0f - std::exp(-8.0f * dt);
        for (std::size_t i = 0; i < particles.size(); ++i) {
            auto& p = particles[i];
            //           .
            const float phase = static_cast<float>(i) * 2.399963f;
            const float t = state.timeSeconds;
            const glm::vec3 target = shakeStrength * glm::vec3(
                9.0f * shakeDirection + 4.5f * std::sin(phase + 5.0f * t),
                4.5f + 5.0f * std::cos(phase + 4.0f * t),
                6.5f * std::sin(phase + 3.0f * t));
            p.drift += (target - p.drift) * blend;
            const glm::vec3 previous = p.position;
            p.position += (p.drift + glm::vec3(0.0f, -p.fallSpeed, 0.0f)) * dt;
            float roof = roofHeight(p.position.x, p.position.z);
            if (previous.y >= roof && p.position.y <= roof && roof > 0.f) {
                if (accumulation && shakeStrength < .25f) roofSnow = glm::min(VisibleRoofDepth, roofSnow + .00024f * DepositScale);
                respawn(p);continue;
            }
            float tree = treeHeight(p.position.x, p.position.z);
            if (previous.y >= tree && p.position.y <= tree && tree > 0.f) {
                if (accumulation && shakeStrength < .25f) treeSnow = glm::min(1.f, treeSnow + .001f);
                // Preserve the original ground deposition rate by letting flakes continue.
            }
            if (p.position.y <= glm::max(GroundY, FloorY + groundHeight(p.position.x, p.position.z) + .02f)) {
                if (accumulation && shakeStrength < .25f) deposit(p.position.x, p.position.z);
                respawn(p);
                continue;
            }
            //          .
            const float radius = SnowRadius - 0.01f;
            const float distanceSquared = glm::dot(p.position, p.position);
            if (distanceSquared > radius * radius) {
                const glm::vec3 normal = p.position / std::sqrt(distanceSquared);
                p.position = normal * radius;
                glm::vec3 velocity = p.drift + glm::vec3(0.0f, -p.fallSpeed, 0.0f);
                const float outward = glm::dot(velocity, normal);
                if (outward > 0.0f) velocity -= 1.5f * outward * normal;
                p.drift = velocity + glm::vec3(0.0f, p.fallSpeed, 0.0f);
                if (p.position.y <= GroundY) { if (accumulation && shakeStrength < .25f) deposit(p.position.x, p.position.z); respawn(p); }
            }
        }
    }

    void onKey(SceneState& state, int key, int action) {
        if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
        if (key == GLFW_KEY_LEFT_BRACKET) state.domeAlpha = glm::max(.05f, state.domeAlpha - .05f);
        if (key == GLFW_KEY_RIGHT_BRACKET) state.domeAlpha = glm::min(.65f, state.domeAlpha + .05f);
        if (key == GLFW_KEY_F6 && action == GLFW_PRESS) {
            previewSnow();
            titleTimer = 1.f;
        }
        if (key == GLFW_KEY_G && action == GLFW_PRESS) {
            accumulation = !accumulation;
            titleTimer = 1.f;
            std::cout << "[Snow V5] Accumulation " << (accumulation ? "ON" : "OFF") << std::endl;
        }
        // N main.cpp  .     .
        //   update()      .
    }

    void render(const RenderContext& context, const SceneState& state) {
        renderSurfaces(context, state);
        renderHouseLight(context, state);
        if (!state.snowEnabled || !snowVAO || particles.empty()) return;
        if (!context.program && !flakeProgram) return;

        //      .
        for (std::size_t i = 0; i < particles.size(); ++i) {
            snowVertices[i] = Vertex{ particles[i].position,
                                    glm::vec3(0.0f, 1.0f, 0.0f),
                                    glm::vec2(2.5f + float(i % 9) * .48f, float(i) * 2.399963f + state.timeSeconds * (.4f + float(i % 5) * .2f)) };
        }

        //    ,    .
        GLint oldProgram = 0, oldVAO = 0, oldVBO = 0;
        GLfloat oldPointSize = 1.0f;
        glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);
        glGetFloatv(GL_POINT_SIZE, &oldPointSize);
        GLboolean oldProgramPointSize = glIsEnabled(GL_PROGRAM_POINT_SIZE);

        if (flakeProgram && context.view && context.projection) {
            GLboolean blend = glIsEnabled(GL_BLEND), depthWrite;glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
            GLint sr, dr, sa, da, er, ea;glGetIntegerv(GL_BLEND_SRC_RGB, &sr);glGetIntegerv(GL_BLEND_DST_RGB, &dr);glGetIntegerv(GL_BLEND_SRC_ALPHA, &sa);glGetIntegerv(GL_BLEND_DST_ALPHA, &da);glGetIntegerv(GL_BLEND_EQUATION_RGB, &er);glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &ea);
            glUseProgram(flakeProgram);glUniformMatrix4fv(glGetUniformLocation(flakeProgram, "view"), 1, GL_FALSE, glm::value_ptr(*context.view));glUniformMatrix4fv(glGetUniformLocation(flakeProgram, "projection"), 1, GL_FALSE, glm::value_ptr(*context.projection));
            glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);glEnable(GL_PROGRAM_POINT_SIZE);
            glBindVertexArray(snowVAO);glBindBuffer(GL_ARRAY_BUFFER, snowVBO);glBufferSubData(GL_ARRAY_BUFFER, 0, snowVertices.size() * sizeof(Vertex), snowVertices.data());glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(snowVertices.size()));
            glDepthMask(depthWrite);glBlendFuncSeparate(sr, dr, sa, da);glBlendEquationSeparate(er, ea);if (!blend)glDisable(GL_BLEND);if (!oldProgramPointSize)glDisable(GL_PROGRAM_POINT_SIZE);
            glBindVertexArray(oldVAO);glBindBuffer(GL_ARRAY_BUFFER, oldVBO);glUseProgram(oldProgram);return;
        }
        if (!context.program) return;
        glUseProgram(context.program);
        const GLint modelLoc = glGetUniformLocation(context.program, "uModel");
        const GLint colorLoc = glGetUniformLocation(context.program, "uColor");
        const GLint alphaLoc = glGetUniformLocation(context.program, "uAlpha");
        GLfloat oldModel[16], oldColor[3], oldAlpha;
        glGetUniformfv(context.program, modelLoc, oldModel);
        glGetUniformfv(context.program, colorLoc, oldColor);
        glGetUniformfv(context.program, alphaLoc, &oldAlpha);

        //      Model   .
        // View, Projection,  main.cpp    .
        const glm::mat4 model(1.0f);
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));
        glUniform3f(colorLoc, 1.0f, 1.0f, 1.0f);
        glUniform1f(alphaLoc, 1.0f);

        glBindVertexArray(snowVAO);
        glBindBuffer(GL_ARRAY_BUFFER, snowVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0, snowVertices.size() * sizeof(Vertex), snowVertices.data());
        // GLSL         .
        glDisable(GL_PROGRAM_POINT_SIZE);
        glPointSize(SnowPointSize);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(snowVertices.size()));

        //        .
        glPointSize(oldPointSize);
        if (oldProgramPointSize) glEnable(GL_PROGRAM_POINT_SIZE);
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, oldModel);
        glUniform3fv(colorLoc, 1, oldColor);
        glUniform1f(alphaLoc, oldAlpha);
        glBindVertexArray(static_cast<GLuint>(oldVAO));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldVBO));
        glUseProgram(static_cast<GLuint>(oldProgram));
    }

    void reset(SceneState& state) {
        state.snowEnabled = false;
        snowDepth = 0.0f;
        for (auto& row : heights)for (auto& h : row)h = 0.f;
        roofSnow = 0.f;treeSnow = 0.f;liftBudget = 0.f;snowMeshDirty = true;titleTimer = 1.f;
        accumulation = true;
        state.domeAlpha = .22f;
        resetParticles();
        // R  . VAO/VBO   .
        //       GPU 
        //   OpenGL    .
    }

} // namespace Wonwoo
