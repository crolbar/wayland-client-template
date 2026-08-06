#version 300 es
precision highp float;

vec2 anim(float av, vec2 pos) {
    vec2 p = pos;

    mat2 tmat = mat2(
        1.0, av,
        av, 1.0);

    p *= tmat;

    // clamp
    p = max(vec2(-1, -1), min(vec2(1, 1), p));

    return p;
}

uniform float av;
in vec2 pos;
out vec2 v_uv;

void main() {
    gl_Position = vec4(anim(av, pos), 0.0, 1.0);
    v_uv = (pos + 1.0) / 2.0;
}
