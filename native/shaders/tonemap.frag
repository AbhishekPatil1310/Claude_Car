#version 320 es
#include "common.glsl"
in vec2 vUV;
out vec4 o;
uniform sampler2D uTex, uBloom, uExpTex;
uniform sampler3D uLut;
uniform vec2 uOut;
uniform float uEV;
vec3 aces(vec3 c) {
  c = mat3(.59719, .07600, .02840, .35458, .90834, .13383, .04823, .01566, .83777) * c;
  vec3 a = c * (c + .0245786) - .000090537, b = c * (.983729 * c + .4329510) + .238081;
  c = a / b;
  return sat(mat3(1.60475, -.10208, -.00327, -.53108, 1.10813, -.07276, -.07367, -.00605, 1.07602) * c);
}
void main() {
  vec2 uv = vec2(vUV.x, 1. - vUV.y);  // Flutter samples textures top-down
  vec2 t = uRes.zw;
  vec3 c = textureLod(uTex, uv, 0.).rgb, n = textureLod(uTex, uv + vec2(0, t.y), 0.).rgb,
       s = textureLod(uTex, uv - vec2(0, t.y), 0.).rgb, e = textureLod(uTex, uv + vec2(t.x, 0), 0.).rgb,
       w = textureLod(uTex, uv - vec2(t.x, 0), 0.).rgb;
  float ex = texelFetch(uExpTex, ivec2(0), 0).r * exp2(uEV);
  // Contrast-adaptive sharpening restores detail lost to TAA and upscaling.
  vec3 k = c * ex, mn = min(k, min(min(n, s), min(e, w)) * ex), mx = max(k, max(max(n, s), max(e, w)) * ex);
  mn = mn / (1. + mn);
  mx = mx / (1. + mx);
  vec3 am = sqrt(sat(min(mn, 1. - mx) / max(mx, 1e-4))) * -.16;
  vec3 sh = ((n + s + e + w) * ex * am + k) / (1. + 4. * am);
  c = max(sh, 0.);
  c = mix(c, textureLod(uBloom, uv, 0.).rgb * ex, .055);
  vec2 q = uv - .5;
  c *= 1. - dot(q, q) * .42;
  c = aces(c * 1.45);
  c = mix(c * 12.92, 1.055 * pow(max(c, 1e-5), vec3(1. / 2.4)) - .055, step(.0031308, c));
  c = textureLod(uLut, c * (31. / 32.) + .5 / 32., 0.).rgb;
  c += (hash12(gl_FragCoord.xy + mod(uInfo.x, 97.) * 13.7) - .5) * (.014 + 1. / 255.);
  o = vec4(c, 1.);
}
