#version 330 core
in vec3 vWorldPos;
in vec3 vWorldNormal;

uniform vec3 uCameraPos;
uniform float uDomeAlpha;
uniform float uNightFactor;
uniform float uHouseLight;
uniform float uPassWeight;

out vec4 FragColor;

void main() {
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    if (dot(N, V) < 0.0) N = -N;

    // Fresnel rim: curved glass looks clear near center and brighter/thicker along edges
    float ndotv = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = pow(1.0 - ndotv, 2.8);

    // Directional sun/moon specular highlight on the curved glass shell
    vec3 sunDir = normalize(vec3(0.4, 1.0, 0.3));
    vec3 moonDir = normalize(vec3(-0.35, 0.85, -0.4));
    vec3 lightDir = normalize(mix(sunDir, moonDir, uNightFactor));
    vec3 H = normalize(lightDir + V);
    float primarySpec = pow(max(dot(N, H), 0.0), 96.0);

    // Secondary soft overhead reflection band for a spherical glass feel
    vec3 skyH = normalize(normalize(vec3(-0.25, 0.9, 0.45)) + V);
    float secondarySpec = pow(max(dot(N, skyH), 0.0), 32.0) * 0.28;

    // Subtle warm inner reflection when the house light is on
    vec3 toLamp = normalize(vec3(-0.79, 0.68, 0.85) - vWorldPos);
    vec3 lampH = normalize(toLamp + V);
    float lampReflect = pow(max(dot(N, lampH), 0.0), 28.0) * uHouseLight * mix(0.08, 0.35, uNightFactor);

    vec3 rimTint = mix(vec3(0.74, 0.90, 1.0), vec3(0.36, 0.56, 0.88), uNightFactor);
    vec3 specTint = mix(vec3(1.0, 0.99, 0.96), vec3(0.66, 0.80, 1.0), uNightFactor);

    vec3 color = rimTint * (0.55 + 0.45 * fresnel)
               + specTint * (primarySpec * 1.15 + secondarySpec)
               + vec3(1.0, 0.68, 0.30) * lampReflect;

    float alphaScale = clamp(uDomeAlpha / 0.22, 0.2, 2.2);
    float alpha = (fresnel * 0.36 * alphaScale + primarySpec * 0.55 + secondarySpec * 0.22 + lampReflect * 0.25) * uPassWeight;
    alpha = clamp(alpha, 0.0, 0.72);

    FragColor = vec4(color, alpha);
}
