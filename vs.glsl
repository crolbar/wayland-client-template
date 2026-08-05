#version 300 es
precision highp float;
in vec2 pos;
out vec2 v_uv;
void main() {
    mat2 m = mat2(
        1, 0.8,
        0.8, 1);

    vec2 p = pos * m;
    gl_Position = vec4(max(vec2(-1, -1), min(vec2(1, 1), p)), 0.0, 1.0);
    v_uv = (pos + 1.0) / 2.0;
}
