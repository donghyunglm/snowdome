#version 330 core
in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec2 vUV;
in float vTrail;

uniform sampler2D uTexture;
uniform vec3 uCameraPos;
uniform float uNightFactor;
uniform float uHouseLight;
uniform int uKind;
uniform float uSnowDepth;
uniform float uRoofCover;
uniform float uTreeCover;
uniform int uFirstPerson;

out vec4 FragColor;

void main() {
    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);

    vec2 tiledUV = vUV;
    if (uKind == 1 || uKind == 3) {
        tiledUV = vec2(vUV.x * 4.0, vUV.y * 2.0);
    } else if (uKind == 2) {
        tiledUV = vUV * (uFirstPerson != 0 ? 10.0 : 4.0);
    }

    vec3 base = texture(uTexture, tiledUV).rgb;
    float snowMask = 0.0;

    // Kind 1 (house roof) & Kind 3 (thick roof snow cap)
    if (uKind == 1 || uKind == 3) {
        float pattern = 0.50 + 0.22 * sin(vWorldPos.x * 17.0 + sin(vWorldPos.z * 13.0))
                             + 0.20 * cos(vWorldPos.z * 19.0 + vWorldPos.x * 5.0);
        float cover = smoothstep(pattern - 0.24, pattern + 0.24, uRoofCover * 1.5 - 0.25);
        base = mix(base, vec3(0.96, 0.98, 1.0), cover);
        snowMask = cover;
    }

    // Kind 4 (pine tree snow overlay)
    if (uKind == 4) {
        float angle = atan(vWorldPos.z + 0.5, vWorldPos.x - 1.55);
        float edge = 0.48 + 0.16 * sin(angle * 7.0 + vWorldPos.y * 4.0)
                          + 0.10 * cos(angle * 13.0 - vWorldPos.y * 7.0);
        float grain = 0.06 * sin(vWorldPos.x * 39.0 + vWorldPos.y * 23.0) * cos(vWorldPos.z * 35.0);
        float threshold = clamp(edge + grain - 0.20 * vUV.y, 0.12, 0.85);
        float cover = smoothstep(threshold - 0.08, threshold + 0.08, uTreeCover * 0.54);
        if (cover < 0.015) discard;
        base = mix(vec3(0.10, 0.36, 0.20), vec3(0.96, 0.98, 1.0), cover);
        snowMask = cover;
    }

    // Kind 2 (snow ground: brightens and rises strictly where snowflakes actually land)
    if (uKind == 2) {
        float localSnow = max(vWorldPos.y + 0.045, 0.0);
        float cover = smoothstep(0.004, 0.075, localSnow);
        base = mix(base * vec3(0.74, 0.83, 0.93), vec3(0.98, 0.99, 1.0), cover);
        snowMask = mix(0.55, 1.0, cover);

        // Apply snowman footprint trail after accumulation cover so tracks stay visible in deep snow.
        if (vTrail > 0.0) {
            vec3 trailColor = mix(vec3(0.56, 0.70, 0.82), vec3(0.32, 0.44, 0.62), uNightFactor);
            base = mix(base, trailColor, clamp(vTrail * 0.78, 0.0, 0.72));
        }
    }

    // Smooth day/night directional + ambient lighting
    vec3 sunDir = normalize(vec3(0.4, 1.0, 0.3));
    vec3 moonDir = normalize(vec3(-0.35, 0.85, -0.4));
    vec3 lightDir = normalize(mix(sunDir, moonDir, uNightFactor));

    vec3 ambientColor = mix(vec3(0.42, 0.45, 0.50), vec3(0.14, 0.20, 0.36), uNightFactor);
    vec3 diffuseColor = mix(vec3(0.86, 0.82, 0.74), vec3(0.22, 0.28, 0.46), uNightFactor);

    float ndotl = max(dot(N, lightDir), 0.0);
    vec3 lighting = ambientColor + diffuseColor * ndotl;

    // Subtle crisp Blinn-Phong snow sheen
    vec3 H = normalize(lightDir + V);
    float specPower = mix(20.0, 40.0, snowMask);
    float spec = pow(max(dot(N, H), 0.0), specPower) * mix(0.06, 0.20, snowMask);
    vec3 specColor = mix(vec3(1.0, 0.97, 0.92), vec3(0.45, 0.60, 0.90), uNightFactor);
    lighting += specColor * spec;

    // Dual warm point lights from the exterior house windows
    if (uFirstPerson == 0 && uHouseLight > 0.001) {
        float lampStrength = uHouseLight * mix(0.55, 1.95, uNightFactor);
        for (int i = 0; i < 2; ++i) {
            vec3 lampPos = vec3(i == 0 ? -1.28 : -0.30, 0.68, 0.86);
            vec3 toLamp = lampPos - vWorldPos;
            float dist = length(toLamp);
            vec3 L = toLamp / max(dist, 0.001);
            float atten = 1.0 / (1.0 + 1.45 * dist + 1.35 * dist * dist);
            float wrapNdotL = clamp((dot(N, L) + 0.25) / 1.25, 0.0, 1.0);
            lighting += vec3(1.0, 0.62, 0.22) * wrapNdotL * atten * lampStrength;
        }
    }

    FragColor = vec4(base * lighting, 1.0);
}
