#version 330 core
layout(location = 0) in vec3 aPosition;
// aFlakeProps: x = relative flake size, y = settled blend (0 airborne, 1 settled), z = tumble shimmer
layout(location = 1) in vec3 aFlakeProps;
// aFlakeData: x = rotation angle, y = shape irregularity seed
layout(location = 2) in vec2 aFlakeData;

uniform mat4 uView;
uniform mat4 uProjection;

out vec3 vWorldPos;
out float vAngle;
out float vShapeSeed;
out float vSettled;
out float vShimmer;

void main() {
    vWorldPos = aPosition;
    vec4 viewPos = uView * vec4(aPosition, 1.0);
    gl_Position = uProjection * viewPos;

    float depth = max(1.2, -viewPos.z);
    float baseSize = aFlakeProps.x * mix(78.0, 56.0, aFlakeProps.y) / depth;
    gl_PointSize = clamp(baseSize, 2.2, 11.5);

    vAngle = aFlakeData.x;
    vShapeSeed = aFlakeData.y;
    vSettled = aFlakeProps.y;
    vShimmer = aFlakeProps.z;
}
