#version 300 es
precision highp float;

uniform sampler2D u_texture;

in vec2 v_uv;
out vec4 frag_color;

void main() {
   vec4 tex_color = texture(u_texture, v_uv);
   mat4 m = mat4(
      1, 0, 0, 0,
      0, 1, 0, 0,
      0, 0, 1, 0,
      0, 0, 0, 1);
   frag_color = tex_color * m;
}
