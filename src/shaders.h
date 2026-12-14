#pragma once

namespace shaders {

// GLSL Vertex Shader: 3D wave displacement and world-space Kelvin boat wake
inline constexpr const char* kWaterVS = R"(
#version 330
in vec3 vertexPosition;

uniform mat4 mvp;
uniform mat4 matModel;
uniform float time;
uniform float playerX;
uniform float playerZ;

out vec3 fragPosition;
out float fragFoam;

void main()
{
    vec3 worldPos = (matModel * vec4(vertexPosition, 1.0)).xyz;

    // 3D base waves computed in world space
    float speed = time * 2.5;
    float w1 = sin(worldPos.x * 0.15 + speed) * 0.15;
    float w2 = cos(worldPos.z * 0.15 + speed * 0.8) * 0.1;
    float w3 = sin((worldPos.x + worldPos.z) * 0.05 - speed * 1.2) * 0.1;

    float wake = 0.0;
    float foam = 0.0;
    // Boat bow sits at playerZ - 6.0 (mesh bow z = +5.0 rotated 180 deg, scaled 1.2x)
    float bowZ = playerZ - 6.0;

    if (worldPos.z > bowZ) {
        float distBehindBow = worldPos.z - bowZ;
        float expectedWidth = distBehindBow * 0.35; // V-wake half-angle
        float distFromCenter = abs(worldPos.x - playerX);
        float diff = abs(distFromCenter - expectedWidth);

        // Multi-ridge Kelvin wake
        if (diff < 12.0) {
            float decay = max(0.0, 1.0 - (distBehindBow / 120.0));
            float startRamp = clamp(distBehindBow / 3.0, 0.0, 1.0);

            wake += cos((diff * 0.8) - time * 3.0) * 0.8 * decay * startRamp * exp(-diff * 0.15);
            foam += max(0.0, cos((diff * 0.8) - time * 3.0)) * 1.5 * decay * startRamp * exp(-diff * 0.2);
        }

        // Engine trench & prop wash behind the transom
        if (worldPos.z > playerZ + 4.5 && distFromCenter < expectedWidth) {
            float trenchDecay = 1.0 - clamp((distBehindBow - 10.5) / 40.0, 0.0, 1.0);
            wake -= (1.0 - clamp(distFromCenter / max(expectedWidth, 0.001), 0.0, 1.0)) * trenchDecay * 1.2;

            if (distFromCenter < 3.0) {
                foam += trenchDecay * 2.0;
            }
        }
    }

    float displacement = w1 + w2 + w3 + wake;
    vec3 displacedLocal = vertexPosition + vec3(0.0, displacement, 0.0);
    worldPos.y += displacement;

    fragPosition = worldPos;
    fragFoam = clamp(foam, 0.0, 1.0);
    gl_Position = mvp * vec4(displacedLocal, 1.0);
}
)";

// GLSL Fragment Shader: Procedural micro-ripples, Fresnel sky reflection, specular, and foam
inline constexpr const char* kWaterFS = R"(
#version 330
in vec3 fragPosition;
in float fragFoam;
out vec4 finalColor;

uniform vec4 waterColorUniform;
uniform vec3 viewPos;
uniform float time;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453123);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

void main()
{
    vec2 p = fragPosition.xz * 0.8;
    float speed = time * 0.5;

    float n1 = noise(p + vec2(speed, speed));
    float n2 = noise(p * 2.0 - vec2(speed * 1.5, -speed));
    float n3 = noise(p * 4.0 + vec2(-speed * 2.0, speed * 2.0));
    float ripple = (n1 + n2 * 0.5 + n3 * 0.25) / 1.75;

    float height = fragPosition.y;

    vec3 deepWater = waterColorUniform.rgb * 0.4;
    vec3 shallowWater = waterColorUniform.rgb * 1.2;
    shallowWater = mix(shallowWater, vec3(0.0, 0.8, 1.0), fragFoam * 0.8);

    float waveMix = clamp((height + 1.0) * 0.5, 0.0, 1.0);
    vec3 baseColor = mix(deepWater, shallowWater, waveMix);

    vec3 macroNormal = normalize(vec3(-height * 0.1, 1.0, -height * 0.1));
    vec3 wakePerturb = vec3(
        (noise(p * 10.0 - speed * 15.0) - 0.5) * fragFoam * 2.0,
        0.0,
        (noise(p * 12.0 + speed * 12.0) - 0.5) * fragFoam * 2.0
    );
    vec3 normal = normalize(macroNormal + vec3((ripple - 0.5) * 0.6, 0.0, (ripple - 0.5) * 0.6) + wakePerturb);

    vec3 viewDir = normalize(viewPos - fragPosition);
    vec3 lightDir = normalize(vec3(0.3, 1.0, -0.6));
    vec3 reflectDir = reflect(-lightDir, normal);

    float fresnel = pow(1.0 - max(dot(viewDir, normal), 0.0), 3.0);
    vec3 skyReflection = vec3(0.5, 0.7, 0.9);
    baseColor = mix(baseColor, skyReflection, fresnel * 0.6);

    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 128.0);
    vec3 specular = vec3(1.0, 0.9, 0.8) * spec * 1.5;

    float naturalFoam = smoothstep(0.7, 1.5, height) * noise(p * 8.0 - speed * 4.0);
    float wakeFoam = fragFoam * noise(p * 15.0 - speed * 10.0);

    float totalFoam = clamp(naturalFoam + wakeFoam, 0.0, 1.0);
    vec3 foamColor = vec3(0.9, 0.95, 1.0) * totalFoam;

    finalColor = vec4(baseColor + specular + foamColor, 1.0);
}
)";

} // namespace shaders
