#version 450

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec4 vColor;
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

layout(set = 1, binding = 0) uniform sampler2D baseTex;

layout(push_constant) uniform MaterialPush {
    vec4 baseColor;  // rgb base color factor (linear)
    vec4 pbr;        // x roughness, y metallic, z hasTexture, w wireMode
    vec4 emissive;   // rgb emissive factor
} pc;

const float PI = 3.14159265359;

float distributionGGX(float NdotH, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d + 1e-6);
}

float visibilitySmithGGX(float NdotV, float NdotL, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float gv = NdotL * sqrt(NdotV * NdotV * (1.0 - a2) + a2);
    float gl = NdotV * sqrt(NdotL * NdotL * (1.0 - a2) + a2);
    return 0.5 / (gv + gl + 1e-5);
}

vec3 fresnelSchlick(vec3 f0, float u) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - u, 0.0, 1.0), 5.0);
}

vec3 acesToneMap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 envColor(vec3 dir, int preset) {
    float y = clamp(dir.y, -1.0, 1.0);

    if (preset == 1) {
        // Sunset studio.
        vec3 mid = vec3(0.95, 0.32, 0.12);
        vec3 high = vec3(0.10, 0.08, 0.32);
        vec3 ground = vec3(0.030, 0.015, 0.030);
        vec3 sky = (y >= 0.0) ? mix(mid, high, smoothstep(0.0, 0.9, y))
                              : mix(mid * 0.5, ground, smoothstep(0.0, -0.8, y));
        sky += vec3(1.0, 0.55, 0.25) * pow(max(dot(dir, normalize(vec3(0.2, 0.25, 0.9))), 0.0), 24.0) * 2.6;
        return sky;
    }
    if (preset == 2) {
        // Neon / cyber studio.
        vec3 base = mix(vec3(0.02, 0.035, 0.08), vec3(0.004, 0.006, 0.018), smoothstep(0.0, 0.8, y));
        base += vec3(0.05, 0.75, 0.95) * pow(max(dot(dir, normalize(vec3(0.7, 0.25, 0.6))), 0.0), 12.0) * 1.8;
        base += vec3(0.95, 0.10, 0.55) * pow(max(dot(dir, normalize(vec3(-0.7, 0.15, 0.4))), 0.0), 10.0) * 1.7;
        base += vec3(0.45, 0.25, 0.90) * pow(max(dot(dir, normalize(vec3(0.0, 0.9, -0.4))), 0.0), 8.0) * 0.9;
        if (y < 0.0) base *= 0.35;
        return base;
    }

    // Neutral studio (also used by Material mode).
    vec3 base = mix(vec3(0.55, 0.62, 0.72), vec3(0.08, 0.12, 0.20), smoothstep(0.0, 1.0, y));
    if (y < 0.0) {
        base = mix(vec3(0.55, 0.62, 0.72) * 0.25, vec3(0.02, 0.025, 0.035), smoothstep(0.0, -0.6, y));
    }
    base += vec3(1.0, 0.92, 0.80) * pow(max(dot(dir, normalize(vec3(0.5, 0.7, 0.6))), 0.0), 28.0) * 3.0;
    base += vec3(0.35, 0.65, 1.0) * pow(max(dot(dir, normalize(vec3(-0.6, 0.3, 0.5))), 0.0), 10.0) * 0.9;
    float stripe = smoothstep(0.86, 0.98, y) * smoothstep(0.15, 0.25, abs(dir.x));
    base += vec3(1.0, 0.96, 0.90) * stripe * 1.2;
    return base;
}

vec3 directLight(vec3 N, vec3 V, vec3 L, vec3 lightColor, vec3 diffuseColor, vec3 f0, float roughness) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    float NdotV = max(dot(N, V), 1e-4);
    vec3 H = normalize(V + L);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);
    vec3 F = fresnelSchlick(f0, HdotV);
    vec3 spec = F * distributionGGX(NdotH, roughness) * visibilitySmithGGX(NdotV, NdotL, roughness);
    vec3 diff = (1.0 - F) * diffuseColor / PI;
    return (diff + spec) * lightColor * NdotL;
}

void main() {
    // Wireframe overlay pass: flat amber lines, no shading.
    if (pc.pbr.w > 0.5) {
        outColor = vec4(1.0, 0.74, 0.36, 1.0);
        return;
    }

    int mode = int(frame.keyLightDir.w + 0.5);
    int solidStyle = int(frame.params.x + 0.5);
    int preset = (mode == 2) ? int(frame.params.y + 0.5) : 0;

    vec3 N = normalize(vNormal);
    if (!(dot(N, N) > 0.5)) N = vec3(0.0, 1.0, 0.0);
    vec3 V = normalize(frame.cameraPos.xyz - vWorldPos);
    float NdotV = max(dot(N, V), 1e-4);

    // ------------------------------------------------------------------
    // SOLID MODE - workbench clay / normal preview (ignores textures)
    // ------------------------------------------------------------------
    if (mode == 0) {
        if (solidStyle == 2) {
            vec3 nv = normalize((frame.view * vec4(N, 0.0)).xyz);
            outColor = vec4(nv * 0.5 + 0.5, 1.0);
            return;
        }

        vec3 albedo = (solidStyle == 0) ? vec3(0.64, 0.67, 0.72) : vec3(0.74, 0.38, 0.25);
        vec3 L1 = normalize(vec3(0.45, 0.80, 0.55));
        vec3 L2 = normalize(vec3(-0.70, 0.25, 0.45));
        vec3 L3 = normalize(vec3(-0.25, 0.40, -0.85));
        float d1 = max(dot(N, L1), 0.0);
        float d2 = max(dot(N, L2), 0.0);
        float d3 = max(dot(N, L3), 0.0);

        vec3 H1 = normalize(L1 + V);
        float specPower = (solidStyle == 0) ? 40.0 : 16.0;
        float specStrength = (solidStyle == 0) ? 0.34 : 0.16;
        float spec = pow(max(dot(N, H1), 0.0), specPower) * specStrength;

        float rim = pow(1.0 - NdotV, 3.0) * (0.35 + 0.45 * max(N.y, 0.0));
        vec3 col = albedo * (0.16
                 + 0.95 * d1 * vec3(1.00, 0.94, 0.86)
                 + 0.32 * d2 * vec3(0.55, 0.72, 1.00)
                 + 0.20 * d3 * vec3(1.00, 0.80, 0.65));
        col += vec3(1.0, 0.92, 0.82) * spec * d1;
        col += vec3(0.55, 0.72, 1.0) * rim * (solidStyle == 0 ? 0.34 : 0.27);

        col *= frame.fillLightDir.w;
        col = acesToneMap(col * 1.10);
        col = pow(col, vec3(1.0 / 2.2));
        outColor = vec4(col, 1.0);
        return;
    }

    // ------------------------------------------------------------------
    // MATERIAL / RENDER MODES - metallic-roughness PBR preview
    // ------------------------------------------------------------------
    vec3 base = pc.baseColor.rgb * vColor.rgb;
    if (pc.pbr.z > 0.5) {
        vec3 tex = texture(baseTex, vec2(vUv.x, 1.0 - vUv.y)).rgb;
        tex = pow(max(tex, vec3(0.0)), vec3(2.2));
        base *= tex;
    }
    base = clamp(base, 0.0, 1.0);

    float roughness = clamp(pc.pbr.x, 0.045, 1.0);
    float metallic = clamp(pc.pbr.y, 0.0, 1.0);
    vec3 f0 = mix(vec3(0.04), base, metallic);
    vec3 diffuseColor = base * (1.0 - metallic);

    vec3 keyDir = normalize(frame.keyLightDir.xyz);
    vec3 fillDir = normalize(frame.fillLightDir.xyz);
    vec3 rimDir = normalize(frame.rimLightDir.xyz);

    vec3 keyCol;
    vec3 fillCol;
    vec3 rimCol;
    vec3 ambCol;

    if (mode == 1) {
        keyCol = vec3(1.00, 0.97, 0.93) * 3.0;
        fillCol = vec3(0.55, 0.72, 1.00) * 1.3;
        rimCol = vec3(1.00, 0.86, 0.72) * 1.6;
        ambCol = vec3(0.24, 0.27, 0.32);
    } else if (preset == 1) {
        keyCol = vec3(1.00, 0.62, 0.36) * 3.6;
        fillCol = vec3(0.48, 0.35, 0.95) * 1.2;
        rimCol = vec3(1.00, 0.45, 0.25) * 2.4;
        ambCol = vec3(0.15, 0.09, 0.15);
    } else if (preset == 2) {
        keyCol = vec3(0.25, 0.80, 1.00) * 3.0;
        fillCol = vec3(0.95, 0.18, 0.68) * 1.8;
        rimCol = vec3(0.55, 0.45, 1.00) * 2.2;
        ambCol = vec3(0.06, 0.09, 0.16);
    } else {
        keyCol = vec3(1.00, 0.96, 0.90) * 3.2;
        fillCol = vec3(0.55, 0.72, 1.00) * 1.3;
        rimCol = vec3(1.00, 0.80, 0.60) * 1.8;
        ambCol = vec3(0.20, 0.24, 0.30);
    }

    vec3 col = vec3(0.0);
    col += directLight(N, V, keyDir, keyCol, diffuseColor, f0, roughness);
    col += directLight(N, V, fillDir, fillCol, diffuseColor, f0, roughness);
    col += directLight(N, V, rimDir, rimCol, diffuseColor, f0, roughness);

    // Procedural studio environment for ambient diffuse + reflections.
    float envStrength = (mode == 1) ? 0.55 : 0.95;
    vec3 R = reflect(-V, N);
    vec3 envDiffuse = envColor(N, preset);
    vec3 envSpecular = envColor(R, preset);
    vec3 envUp = envColor(vec3(0.0, 1.0, 0.0), preset);
    vec3 envDown = envColor(vec3(0.0, -1.0, 0.0), preset);
    vec3 envAverage = mix(envUp, envDown, 0.45);
    vec3 prefiltered = mix(envSpecular, envAverage, roughness * roughness);
    vec3 Fenv = f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(clamp(1.0 - NdotV, 0.0, 1.0), 5.0);

    col += diffuseColor * envDiffuse * 0.35 * envStrength;
    col += Fenv * prefiltered * mix(1.0, 0.35, roughness) * envStrength;
    col += ambCol * base * 0.15;
    col += pc.emissive.rgb * 0.8;

    col *= frame.fillLightDir.w;

    if (mode == 1) {
        col = col / (col + vec3(1.0)) * 1.18;
    } else {
        col = acesToneMap(col * 0.90);
    }
    col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2));

    outColor = vec4(col, 1.0);
}
