#pragma once
#include <GL/glm/glm.hpp>
#include <GL/glm/gtc/matrix_transform.hpp>
#include "Mesh.h"

struct SceneState {
    float timeSeconds = 0.0f;
    float deltaTime = 0.0f;
    bool night = false;
    bool houseLight = true;
    bool snowEnabled = false;
    bool autoTour = false;
    bool firstPerson = false;
    float firstPersonYaw = -1.5707963f;
    float firstPersonPitch = 0.0f;
    bool domeVisible = true;
    float domeAlpha = 0.22f;
    glm::vec3 snowmanPosition{0.0f, 0.0f, 0.0f};
};

struct RenderContext {
    GLuint program = 0;
    const glm::mat4* view = nullptr;
    const glm::mat4* projection = nullptr;
    glm::vec3 cameraPosition{0.0f};
};

