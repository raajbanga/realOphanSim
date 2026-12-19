#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inMat;  // rgb base color, a roughness
layout(location = 0) out vec3 vPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vMat;
void main() {
    vPos = inPos;
    vNormal = inNormal;
    vMat = inMat;
    gl_Position = F.viewProj * vec4(inPos, 1.0);
}
