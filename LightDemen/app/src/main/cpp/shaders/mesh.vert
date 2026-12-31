#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inColor;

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

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec4 vColor;

void main() {
    // Geometry is normalized to world space on the CPU, so the model matrix is identity.
    vWorldPos = inPos;
    vNormal = inNormal;
    vUv = inUv;
    vColor = inColor;
    gl_Position = frame.viewProj * vec4(inPos, 1.0);
}
