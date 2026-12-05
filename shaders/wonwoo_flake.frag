#version 330 core
in vec3 vWorldPos;
in float vAngle;
in float vShapeSeed;
in float vSettled;
in float vShimmer;

uniform float uNightFactor;
uniform float uHouseLight;
uniform int uFirstPerson;

out vec4 FragColor;

void main() {
    vec2 p = gl_PointCoord * 2.0 - 1.0;

    // Slight anisotropic tumble squash while drifting in fluid, flatter when settled
    float ca = cos(vAngle);
    float sa = sin(vAngle);
    vec2 rp = vec2(ca * p.x - sa * p.y, sa * p.x + ca * p.y);
    rp.y *= mix(1.0 + 0.25 * sin(vAngle * 1.7 + vShapeSeed), 1.35, vSettled);

    float r = length(rp);
    float theta = atan(rp.y, rp.x);

    // Fine irregular snow-globe micro-flake silhouette (organic bumpy speck, matte white)
    float edgeNoise = 0.14 * sin(theta * 3.0 + vShapeSeed * 6.2831)
                    + 0.09 * cos(theta * 5.0 - vShapeSeed * 9.4247);
    float radius = 0.74 + edgeNoise;
    float shape = 1.0 - smoothstep(radius * 0.48, radius, r);

    float baseAlpha = mix(0.84, 0.76, vSettled);
    float alpha = shape * baseAlpha;
    if (alpha < 0.04) discard;

    // Matte-white water-globe flake with subtle specular tumble glint
    vec3 dayColor = vec3(0.95, 0.97, 1.0) + vec3(0.05) * vShimmer;
    vec3 nightColor = vec3(0.56, 0.68, 0.88) + vec3(0.10, 0.12, 0.16) * vShimmer;
    vec3 color = mix(dayColor, nightColor, uNightFactor);

    // Subtle warm tint when illuminated by the cabin windows
    if (uFirstPerson == 0 && uHouseLight > 0.001) {
        vec3 windowCenter = vec3(-0.79, 0.68, 0.85);
        float dist = length(vWorldPos - windowCenter);
        float warmGlow = uHouseLight * mix(0.14, 0.88, uNightFactor) / (1.0 + 0.55 * dist * dist);
        color += vec3(1.0, 0.66, 0.26) * warmGlow;
    }

    FragColor = vec4(min(color, vec3(1.0)), alpha);
}
