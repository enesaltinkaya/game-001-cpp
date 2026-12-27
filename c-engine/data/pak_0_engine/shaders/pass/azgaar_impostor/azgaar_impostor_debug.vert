#version 460

// ── Azgaar impostor debug view vertex shader (Phase 1 atlas dump) ──────────
// Fullscreen triangle; UVs map image row 0 to texture row 0 (upright atlas).

layout(location = 0) out vec2 outUV;

void main() {
    vec2 position;
    if (gl_VertexIndex == 0) {
        position = vec2(-1.0, -1.0);
    } else if (gl_VertexIndex == 1) {
        position = vec2(3.0, -1.0);
    } else {
        position = vec2(-1.0, 3.0);
    }
    outUV       = position * 0.5 + 0.5;
    gl_Position = vec4(position, 0.0, 1.0);
}
