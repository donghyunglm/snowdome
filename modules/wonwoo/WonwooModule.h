#pragma once
#include "Scene.h"
namespace Wonwoo {
void initialize(SceneState& state);
void update(SceneState& state, float deltaTime);
void onKey(SceneState& state, int key, int action);
void render(const RenderContext& context, const SceneState& state);
void reset(SceneState& state);
}

