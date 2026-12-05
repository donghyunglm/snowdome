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

namespace {
    // 2단계: 기본 눈 내리기 + 오른쪽 마우스 흔들기. 공통 좌표계: y-up, 돔 반지름 5.
    constexpr std::size_t SnowCount = 350;
    constexpr float SnowRadius = 4.8f; // 유리 표면과 약간의 간격
    constexpr float GroundY = 0.06f;  // 바닥 위에서 재생성
    constexpr float SpawnDiskRadius = 4.4f;
    constexpr float SnowPointSize = 4.0f;
    constexpr unsigned int SnowSeed = 2026;

    struct SnowParticle {
        glm::vec3 position;
        float fallSpeed;
        glm::vec3 drift{ 0.0f }; // 흔들림으로 생기는 추가 속도
    };

    std::vector<SnowParticle> particles;
    std::vector<Vertex> snowVertices; // 기존 위치3 + 법선3 + UV2 형식
    std::mt19937 randomEngine(SnowSeed);
    GLuint snowVAO = 0;
    GLuint snowVBO = 0;

    // 오른쪽 드래그 입력은 기존 GLFW 콜백을 변경하지 않고 직접 읽는다.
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
            // 픽셀/초: 프레임 속도에 관계없이 빠른 드래그일수록 강하게 흔들린다.
            const float speed = static_cast<float>((x - previousMouseX) / elapsed);
            target = glm::clamp((std::abs(speed) - 40.0f) / 350.0f, 0.0f, 1.0f);
            if (target > 0.0f) shakeDirection = speed > 0.0f ? 1.0f : -1.0f;
        }
        previousMouseX = x;
        rightWasDown = down;
        // 입력이 멈추면 지수적으로 감쇠한다.
        const float rate = target > shakeStrength ? 20.0f : 0.85f;
        shakeStrength += (target - shakeStrength) * (1.0f - std::exp(-rate * dt));
    }


    float randomFloat(float low, float high) {
        return std::uniform_real_distribution<float>(low, high)(randomEngine);
    }

    // 처음에는 돔 내부 전체에 눈을 분포시킨다.
    SnowParticle initialParticle() {
        glm::vec3 p;
        do {
            p = glm::vec3(randomFloat(-SnowRadius, SnowRadius),
                randomFloat(GroundY, SnowRadius),
                randomFloat(-SnowRadius, SnowRadius));
        } while (glm::dot(p, p) > SnowRadius * SnowRadius);
        return { p, randomFloat(0.55f, 1.5f) };
    }

    // 바닥에 도착한 눈을 반구의 윗면 바로 안쪽에서 다시 생성한다.
    void respawn(SnowParticle& particle) {
        float x, z;
        do {
            x = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
            z = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
        } while (x * x + z * z > SpawnDiskRadius * SpawnDiskRadius);
        float y = std::sqrt(SnowRadius * SnowRadius - x * x - z * z) - 0.05f;
        particle.position = glm::vec3(x, y, z);
        particle.fallSpeed = randomFloat(0.55f, 1.5f);
        particle.drift = glm::vec3(0.0f);
    }


    // 3단계: 공통 셰이더를 그대로 사용하는 창문/바닥 조명 표현.
    // main.cpp의 집 위치 및 창문 좌표와 일치한다.
    float snowDepth = 0.0f;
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
        // 기존 창문 앞면 z=0.77보다 약간 앞에 배치하여 z-fighting 방지.
        for (float x : {-1.28f, -0.3f}) {
            const glm::vec3 a(x - .15f, .53f, .772f), b(x + .15f, .53f, .772f);
            const glm::vec3 c(x + .15f, .83f, .772f), d(x - .15f, .83f, .772f);
            const glm::vec3 n(0, 0, 1);
            for (auto p : { a,b,c,a,c,d }) add(p, n);
        }
        // 바닥 윗면 y=-0.045. 집 앞에 타원형 조명 띠를 만든다.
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
        // 창문은 눈이 꺼져 있어도 L키 상태에 따라 표시한다.
        glDisable(GL_BLEND); glDepthMask(GL_TRUE); glUniform1f(alpha, 1.0f);
        glUniform1f(ambient, state.houseLight ? 1.0f : .12f);
        if (state.houseLight) glUniform3f(color, 1.0f, .66f, .22f);
        else glUniform3f(color, .15f, .23f, .32f);
        glDrawArrays(GL_TRIANGLES, 0, 12);
        // 실제 점광원 대신 바닥 위에 감쇠하는 따뜻한 색을 가산 합성한다.
        if (state.houseLight) {
            const glm::mat4 glowModel = glm::translate(glm::mat4(1.0f), glm::vec3(0, snowDepth, 0));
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
uniform sampler2D tex; uniform int night, lamp, kind; uniform float depth;
void main(){
 vec3 normal=normalize(N); vec3 base=texture(tex,texUV).rgb;
 if(kind==2 && depth>0.0) base=mix(base,vec3(.98,.99,1),clamp(depth/.045,0,1)*.6);
 if(kind==2 && trailAmount>0.0) base=mix(base,vec3(.56,.70,.79),clamp(trailAmount*.78,0,.72));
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
    void renderSurfaces(const RenderContext& ctx, const SceneState& state) {
        if (!surfaceProgram || !ctx.view || !ctx.projection)return;
        GLint prog = 0, vao = 0, active = 0, tex = 0;glGetIntegerv(GL_CURRENT_PROGRAM, &prog);glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);glGetIntegerv(GL_ACTIVE_TEXTURE, &active);glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
        GLboolean offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);GLfloat factor = 0, units = 0;glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS, &units);glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1, -2);
        glUseProgram(surfaceProgram);auto loc = [](const char* n) {return glGetUniformLocation(surfaceProgram, n);};
        glUniformMatrix4fv(loc("view"), 1, GL_FALSE, glm::value_ptr(*ctx.view));glUniformMatrix4fv(loc("projection"), 1, GL_FALSE, glm::value_ptr(*ctx.projection));glUniform1i(loc("tex"), 0);glUniform1i(loc("night"), state.night);glUniform1i(loc("lamp"), state.houseLight);glUniform1f(loc("depth"), snowDepth);
        // Compute each grid point once, then share heights and normals between triangles.
        constexpr int side = GroundGrid + 1;
        const float groundWidth = state.firstPerson ? 26.4f : 9.4f;
        const float cell = groundWidth / GroundGrid;
        std::vector<float> heights(side * side);
        std::vector<float> trailGrid(side * side);
        for (int z = 0; z < side; ++z) for (int x = 0; x < side; ++x) {
            const glm::vec2 point(-groundWidth * .5f + x * cell, -groundWidth * .5f + z * cell);
            heights[z * side + x] = Harim::snowIndentation(point, snowDepth);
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
        const glm::vec3 positions[3] = { { -.8f,.55f,0 },{ -.8f,1.45f,0 },{ 0,-.045f + snowDepth,0 } };
        const glm::vec3 scales[3] = { { 1.7f,1.1f,1.45f },{ 1.35f,.85f,1.3f },{ groundWidth,1,groundWidth } };
        for (int k = 0;k < 3;++k) {
            if (state.firstPerson && k < 2) continue;
            glm::mat4 m = glm::scale(glm::translate(glm::mat4(1), positions[k]), scales[k]);glUniformMatrix4fv(loc("model"), 1, GL_FALSE, glm::value_ptr(m));glUniform1i(loc("kind"), k);glBindTexture(GL_TEXTURE_2D, surfaceTex[k]);glBindVertexArray(surfaceVAO[k]);glDrawArrays(GL_TRIANGLES, 0, surfaceCount[k]);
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

    void initialize(SceneState&) {
        initializeHouseLight();
        initializeSurfaces();
        resetParticles();
        if (snowVAO != 0) return;

        // 다른 모듈의 VAO/VBO 설정을 유지한다.
        GLint oldVAO = 0, oldVBO = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);

        glGenVertexArrays(1, &snowVAO);
        glGenBuffers(1, &snowVBO);
        glBindVertexArray(snowVAO);
        glBindBuffer(GL_ARRAY_BUFFER, snowVBO);
        // 위치가 매 프레임 바뀌기 때문에 GL_DYNAMIC_DRAW 사용.
        glBufferData(GL_ARRAY_BUFFER, SnowCount * sizeof(Vertex), nullptr, GL_DYNAMIC_DRAW);

        // 공통 scene.vert의 layout(location=0/1/2)와 동일하다.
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
        if (!state.snowEnabled) {
            for (auto& p : particles) p.drift = glm::vec3(0.0f);
            return;
        }
        if (accumulation) snowDepth = glm::min(MaxSnowDepth, snowDepth + .06f * dt);
        const float blend = 1.0f - std::exp(-8.0f * dt);
        for (std::size_t i = 0; i < particles.size(); ++i) {
            auto& p = particles[i];
            // 입자마다 다른 위상을 사용해 눈 전체가 한 덩어리로 움직이지 않게 한다.
            const float phase = static_cast<float>(i) * 2.399963f;
            const float t = state.timeSeconds;
            const glm::vec3 target = shakeStrength * glm::vec3(
                9.0f * shakeDirection + 4.5f * std::sin(phase + 5.0f * t),
                4.5f + 5.0f * std::cos(phase + 4.0f * t),
                6.5f * std::sin(phase + 3.0f * t));
            p.drift += (target - p.drift) * blend;
            p.position += (p.drift + glm::vec3(0.0f, -p.fallSpeed, 0.0f)) * dt;
            if (p.position.y <= GroundY) {
                respawn(p);
                continue;
            }
            // 반구 벽을 넘으면 안쪽 표면으로 되돌리고 바깥 방향 속도를 반사한다.
            const float radius = SnowRadius - 0.01f;
            const float distanceSquared = glm::dot(p.position, p.position);
            if (distanceSquared > radius * radius) {
                const glm::vec3 normal = p.position / std::sqrt(distanceSquared);
                p.position = normal * radius;
                glm::vec3 velocity = p.drift + glm::vec3(0.0f, -p.fallSpeed, 0.0f);
                const float outward = glm::dot(velocity, normal);
                if (outward > 0.0f) velocity -= 1.5f * outward * normal;
                p.drift = velocity + glm::vec3(0.0f, p.fallSpeed, 0.0f);
                if (p.position.y <= GroundY) respawn(p);
            }
        }
    }

    void onKey(SceneState& state, int key, int action) {
        if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
        if (key == GLFW_KEY_LEFT_BRACKET) state.domeAlpha = glm::max(.05f, state.domeAlpha - .05f);
        if (key == GLFW_KEY_RIGHT_BRACKET) state.domeAlpha = glm::min(.65f, state.domeAlpha + .05f);
        if (key == GLFW_KEY_G && action == GLFW_PRESS) accumulation = !accumulation;
        // N은 main.cpp에서 이미 처리한다. 여기서 다시 반전하면 안 된다.
        // 오른쪽 드래그는 update()에서 읽으므로 키 콜백 변경이 필요 없다.
    }

    void render(const RenderContext& context, const SceneState& state) {
        renderSurfaces(context, state);
        renderHouseLight(context, state);
        if (!state.snowEnabled || !snowVAO || !context.program || particles.empty()) return;

        // 공통 셰이더의 정점 형식을 그대로 사용한다.
        for (std::size_t i = 0; i < particles.size(); ++i) {
            snowVertices[i] = Vertex{ particles[i].position,
                                    glm::vec3(0.0f, 1.0f, 0.0f),
                                    glm::vec2(0.0f) };
        }

        // 공통 렌더링 상태를 저장하고, 눈을 그린 후 복원한다.
        GLint oldProgram = 0, oldVAO = 0, oldVBO = 0;
        GLfloat oldPointSize = 1.0f;
        glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVAO);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldVBO);
        glGetFloatv(GL_POINT_SIZE, &oldPointSize);
        GLboolean oldProgramPointSize = glIsEnabled(GL_PROGRAM_POINT_SIZE);

        glUseProgram(context.program);
        const GLint modelLoc = glGetUniformLocation(context.program, "uModel");
        const GLint colorLoc = glGetUniformLocation(context.program, "uColor");
        const GLint alphaLoc = glGetUniformLocation(context.program, "uAlpha");
        GLfloat oldModel[16], oldColor[3], oldAlpha;
        glGetUniformfv(context.program, modelLoc, oldModel);
        glGetUniformfv(context.program, colorLoc, oldColor);
        glGetUniformfv(context.program, alphaLoc, &oldAlpha);

        // 눈 위치는 이미 월드 좌표이므로 Model 행렬은 단위 행렬.
        // View, Projection, 조명은 main.cpp의 현재 설정을 그대로 사용한다.
        const glm::mat4 model(1.0f);
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));
        glUniform3f(colorLoc, 1.0f, 1.0f, 1.0f);
        glUniform1f(alphaLoc, 1.0f);

        glBindVertexArray(snowVAO);
        glBindBuffer(GL_ARRAY_BUFFER, snowVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0, snowVertices.size() * sizeof(Vertex), snowVertices.data());
        // GLSL을 바꾸지 않고 고정 픽셀 크기의 점으로 한 번에 렌더링.
        glDisable(GL_PROGRAM_POINT_SIZE);
        glPointSize(SnowPointSize);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(snowVertices.size()));

        // 유리구 및 다른 모듈 렌더링에 영향을 남기지 않는다.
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
        accumulation = true;
        state.domeAlpha = .22f;
        resetParticles();
        // R키는 초기화만 수행한다. VAO/VBO를 다시 생성하지 않는다.
        // 현재 공통 인터페이스에는 종료 함수가 없으므로 GPU 객체는
        // 프로그램의 유일한 OpenGL 컨텍스트가 종료될 때 해제된다.
    }

} // namespace Wonwoo
