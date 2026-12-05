#pragma once
#include "Scene.h"
namespace Harim {
float snowIndentation(glm::vec2 point, float snow);
float snowTrailAmount(glm::vec2 point);
void initialize(SceneState& state);
void update(SceneState& state, float deltaTime);
void onKey(SceneState& state, int key, int action);
void render(const RenderContext& context, const SceneState& state);
void reset(SceneState& state);
void shutdown();
}

