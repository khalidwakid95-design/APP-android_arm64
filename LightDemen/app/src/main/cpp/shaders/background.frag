#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform FrameUbo {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 view;
    vec4 cameraPos;     // xyz = position, w = time
    vec4 keyLightDir;   // xyz = direction, w = mode (0 solid, 1 material, 2 render)
    vec4 fillLightDir;  // xyz = direction, w = exposure
    vec4 rimLightDir;   // xyz = direction, w = env intensity
    vec4 params;        // x = solid style, y = render preset, z = wireframe, w = aspect
    vec4 extra;         // x = show grid, y = show shadow
} frame;

void main() {
    int mode = int(frame.keyLightDir.w + 0.5);
    int preset = (mode == 2) ? int(frame.params.y + 0.5) : 0;
    vec2 uv = vUv;
    float aspect = max(frame.params.w, 0.01);

    vec3 topColor;
    vec3 bottomColor;
    vec3 glowColor;
    float glowAmount;

    if (mode == 0) {
        topColor = vec3(0.010, 0.013, 0.020);
        bottomColor = vec3(0.030, 0.038, 0.055);
        glowColor = vec3(1.00, 0.60, 0.24);
        glowAmount = 0.10;
    } else if (mode == 1) {
        topColor = vec3(0.008, 0.013, 0.020);
        bottomColor = vec3(0.018, 0.032, 0.042);
        glowColor = vec3(0.22, 0.70, 0.82);
        glowAmount = 0.11;
    } else if (preset == 0) {
        topColor = vec3(0.008, 0.012, 0.020);
        bottomColor = vec3(0.022, 0.034, 0.050);
        glowColor = vec3(0.95, 0.62, 0.30);
        glowAmount = 0.15;
    } else if (preset == 1) {
        topColor = vec3(0.030, 0.012, 0.058);
        bottomColor = vec3(0.095, 0.025, 0.020);
        glowColor = vec3(1.00, 0.34, 0.16);
        glowAmount = 0.34;
    } else {
        topColor = vec3(0.004, 0.010, 0.032);
        bottomColor = vec3(0.008, 0.040, 0.058);
        glowColor = vec3(0.10, 0.65, 0.95);
        glowAmount = 0.26;
    }

    float t = smoothstep(0.0, 1.0, uv.y);
    vec3 col = mix(topColor, bottomColor, t);

    vec2 dp = (uv - vec2(0.5, 0.47)) * vec2(aspect, 1.0);
    float glow = exp(-dot(dp, dp) * 3.4);
    col += glowColor * glow * glowAmount;

    if (mode == 2 && preset == 2) {
        vec2 dp2 = (uv - vec2(0.20, 0.64)) * vec2(aspect, 1.0);
        col += vec3(0.85, 0.10, 0.55) * exp(-dot(dp2, dp2) * 7.0) * 0.34;
    }

    // Soft vignette.
    vec2 q = uv - 0.5;
    col *= 1.0 - dot(q, q) * 0.42;

    // Gamma to display space + small dither to hide banding.
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));
    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    col += noise * (1.0 / 255.0);

    outColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
