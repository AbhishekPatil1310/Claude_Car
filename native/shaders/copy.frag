#version 320 es
precision highp float;
in vec2 vUV;
out vec4 o;
uniform sampler2D uTex;
void main() {
  o = textureLod(uTex, vUV, 0.);
}
