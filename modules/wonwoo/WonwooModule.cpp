#include "WonwooModule.h"
#include <GL/glm/gtc/type_ptr.hpp>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

namespace {
// 1단계: 기본 눈 내리기. 공통 좌표계: y-up, 돔 반지름 5.
constexpr std::size_t SnowCount = 350;
constexpr float SnowRadius = 4.8f; // 유리 표면과 약간의 간격
constexpr float GroundY = 0.06f;  // 바닥 위에서 재생성
constexpr float SpawnDiskRadius = 4.4f;
constexpr float SnowPointSize = 4.0f;
constexpr unsigned int SnowSeed = 2026;

struct SnowParticle {
    glm::vec3 position;
    float fallSpeed;
};

std::vector<SnowParticle> particles;
std::vector<Vertex> snowVertices; // 기존 위치3 + 법선3 + UV2 형식
std::mt19937 randomEngine(SnowSeed);
GLuint snowVAO = 0;
GLuint snowVBO = 0;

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
    return {p, randomFloat(0.55f, 1.5f)};
}

// 바닥에 도착한 눈을 반구의 윗면 바로 안쪽에서 다시 생성한다.
void respawn(SnowParticle& particle) {
    float x, z;
    do {
        x = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
        z = randomFloat(-SpawnDiskRadius, SpawnDiskRadius);
    } while (x*x + z*z > SpawnDiskRadius * SpawnDiskRadius);
    float y = std::sqrt(SnowRadius * SnowRadius - x*x - z*z) - 0.05f;
    particle.position = glm::vec3(x, y, z);
    particle.fallSpeed = randomFloat(0.55f, 1.5f);
}

void resetParticles() {
    randomEngine.seed(SnowSeed);
    particles.resize(SnowCount);
    snowVertices.resize(SnowCount);
    for (auto& p : particles) p = initialParticle();
}
}

namespace Wonwoo {

void initialize(SceneState&) {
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
    // N키는 이미 main.cpp에서 snowEnabled를 반전한다.
    if (!state.snowEnabled || deltaTime <= 0.0f) return;
    // 디버거 정지 등으로 프레임 간격이 비정상적으로 길어진 경우 제한.
    const float dt = (deltaTime > 0.1f) ? 0.1f : deltaTime;
    for (auto& p : particles) {
        p.position.y -= p.fallSpeed * dt;
        if (p.position.y <= GroundY) respawn(p);
    }
}

void onKey(SceneState&, int, int) {
    // N은 main.cpp에서 이미 처리한다. 여기서 다시 반전하면 안 된다.
    // Space 흔들기 기능은 기본 눈 내리기 테스트 후 추가한다.
}

void render(const RenderContext& context, const SceneState& state) {
    if (!state.snowEnabled || !snowVAO || !context.program || particles.empty()) return;

    // 공통 셰이더의 정점 형식을 그대로 사용한다.
    for (std::size_t i = 0; i < particles.size(); ++i) {
        snowVertices[i] = Vertex{particles[i].position,
                                glm::vec3(0.0f, 1.0f, 0.0f),
                                glm::vec2(0.0f)};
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
    resetParticles();
    // R키는 초기화만 수행한다. VAO/VBO를 다시 생성하지 않는다.
    // 현재 공통 인터페이스에는 종료 함수가 없으므로 GPU 객체는
    // 프로그램의 유일한 OpenGL 컨텍스트가 종료될 때 해제된다.
}

} // namespace Wonwoo

