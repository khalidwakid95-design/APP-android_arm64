#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform FrameUbo {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 view;
    vec4 cameraPos;
    vec4 keyLightDir;
    vec4 fillLightDir;
    vec4 rimLightDir;
    vec4 params;
    vec4 extra;
} frame;

void main() {
    // Ray through this pixel, reconstructed from the inverse view-projection.
    vec2 ndc = vUv * 2.0 - 1.0;
    vec4 nearH = frame.invViewProj * vec4(ndc, 0.0, 1.0);
    vec4 farH = frame.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 ro = nearH.xyz / nearH.w;
    vec3 rd = farH.xyz / farH.w - ro;

    if (abs(rd.y) < 1e-5) discard;
    float t = -ro.y / rd.y;
    if (t <= 0.0 || t > 250.0) discard;

    vec3 pos = ro + rd * t;
    vec2 p = pos.xz;

    int mode = int(frame.keyLightDir.w + 0.5);
    int preset = (mode == 2) ? int(frame.params.y + 0.5) : 0;
    float gridStrength = frame.extra.x;

    float dist = length(p);
    float fade = 1.0 - smoothstep(5.5, 17.0, dist);
    fade *= smoothstep(0.0, 0.25, t);

    // Minor grid (0.5 unit cells) and major grid (2 unit cells).
    vec2 gMinor = p * 2.0;
    vec2 dMinor = max(fwidth(gMinor), vec2(1e-5));
    vec2 lMinor = abs(fract(gMinor - 0.5) - 0.5) / dMinor;
    float minorLine = 1.0 - min(min(lMinor.x, lMinor.y), 1.0);

    vec2 gMajor = p * 0.5;
    vec2 dMajor = max(fwidth(gMajor), vec2(1e-5));
    vec2 lMajor = abs(fract(gMajor - 0.5) - 0.5) / dMajor;
    float majorLine = 1.0 - min(min(lMajor.x, lMajor.y), 1.0);

    // Subtle colored world axes.
    float axisXLine = 1.0 - smoothstep(0.0, 0.025, abs(p.y));
    float axisZLine = 1.0 - smoothstep(0.0, 0.025, abs(p.x));

    vec3 minorColor = vec3(0.58, 0.64, 0.76);
    vec3 majorColor = vec3(0.70, 0.76, 0.88);
    if (mode == 2 && preset == 1) {
        minorColor = vec3(0.85, 0.55, 0.42);
        majorColor = vec3(1.0, 0.72, 0.55);
    } else if (mode == 2 && preset == 2) {
        minorColor = vec3(0.35, 0.75, 0.88);
        majorColor = vec3(0.55, 0.88, 0.98);
    }

    float minorA = minorLine * 0.17 * gridStrength;
    float majorA = majorLine * 0.36 * gridStrength;
    float axisA = clamp(axisXLine * 0.55 + axisZLine * 0.55, 0.0, 1.0) * 0.55 * gridStrength;

    vec3 lineColor = minorColor * minorA + majorColor * majorA
                   + vec3(1.0, 0.42, 0.36) * axisXLine * 0.55 * gridStrength
                   + vec3(0.32, 0.65, 1.0) * axisZLine * 0.55 * gridStrength;
    float lineAlpha = clamp(minorA + majorA + axisA, 0.0, 1.0) * fade;

    // Soft contact shadow ellipse under the normalized model.
    float shadowStrength = 0.32;
    if (mode == 1) shadowStrength = 0.46;
    if (mode == 2) shadowStrength = 0.62;

    float ellipse = length(p / vec2(1.05, 0.92));
    float shadow = exp(-ellipse * ellipse * 2.1) * shadowStrength;
    shadow *= smoothstep(0.0, 0.10, t);
    shadow *= frame.extra.y;

    // Premultiplied output (pipeline uses ONE / ONE_MINUS_SRC_ALPHA).
    vec3 premul = lineColor * fade + vec3(0.0, 0.003, 0.007) * shadow * (1.0 - lineAlpha * 0.65);
    float alpha = clamp(lineAlpha + shadow * (1.0 - lineAlpha * 0.65), 0.0, 1.0);

    if (alpha < 0.002) discard;
    outColor = vec4(premul, alpha);
}
