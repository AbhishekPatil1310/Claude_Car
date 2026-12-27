#version 320 es
#include "common.glsl"
layout(location = 0) in vec3 aP;
layout(location = 1) in vec4 aN;    // blade clump: xyz (y 0..1), normal
layout(location = 4) in vec4 iPos;  // xyz, packed scale + rotation
uniform mat4 uVP;
uniform float uGrassR;
out vec3 vP, vN;
out float vY, vT;
out vec4 vClip, vPrevClip;
void main() {
  float sc = fract(iPos.w), rot = floor(iPos.w) / 63. * 6.2832, d = distance(iPos.xz, uCam.xz),
        fade = smoothstep(uGrassR, uGrassR * .72, d);
  float c = cos(rot), s = sin(rot);
  vec3 p = vec3(aP.x * c + aP.z * s, aP.y, -aP.x * s + aP.z * c);
  vec3 b = p * vec3(.85, 1., .85) * (.12 + sc * .55) * fade;
  float t = uCam.w, w = aP.y * aP.y * sc;
  float g = sin(t * 2.1 + iPos.x * .35 + iPos.z * .21) + .4 * sin(t * 5.3 + iPos.x * 1.9);
  vec3 o = vec3(uWind.x, 0., uWind.y) * g * w * .09;
  // The car body flattens grass underneath it.
  vec3 l = (uCarInv * vec4(iPos.xyz, 1.)).xyz;
  float under = smoothstep(1.35, .95, abs(l.x)) * smoothstep(2.7, 2.2, abs(l.z)) * step(abs(l.y), 1.5);
  b.y = mix(b.y, min(b.y, .10), under);
  vP = iPos.xyz + b + o;
  vN = normalize(vec3(aN.x * c + aN.z * s, 1.4, -aN.x * s + aN.z * c));
  vY = aP.y;
  vT = hash12(floor(iPos.xz * 3.));
  gl_Position = uVP * vec4(vP, 1.);
  vClip = uViewProjNJ * vec4(vP, 1.);
  vPrevClip = uPrevViewProjNJ * vec4(vP, 1.);
}
