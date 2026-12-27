#version 320 es
#include "common.glsl"
in vec2 vQ;
in vec4 vC;
in float vK, vZ;
in vec3 vLit;
flat in float vSeed;
out vec4 o;
uniform sampler2D uLin;
uniform float uShimmer;
// kind 0 smoke/dust, 1 snow powder, 2 heat shimmer, 3 droplets/clods, 4 sparks/embers
void main() {
  float r = length(vQ), z = texture(uLin, gl_FragCoord.xy * uRes.zw).r;
  if (r > 1. || z < vZ - .02) discard;
  float soft = sat((z - vZ) / (vK < 2.5 ? .55 : .05)) * sat((vZ - .25) * 1.5),
        n = fbm2(vQ * 1.7 + vSeed * 40., 4);
  if (uShimmer > .5) {
    if (vK < 1.5 || vK > 2.5) discard;
    float a = vC.a * soft * smoothstep(1., .1, r);
    vec2 g = vec2(vnoise(vQ * 4. + vec2(0., -uCam.w * 7.) + vSeed * 9.),
                  vnoise(vQ * 4. + 7. + vec2(0., -uCam.w * 7.))) -
             .5;
    o = vec4(g * a * .5, 0., a);
    return;
  }
  if (vK > 1.5 && vK < 2.5) discard;
  float a;
  vec3 c = vC.rgb * vLit;
  if (vK < 1.5) {
    a = vC.a * soft * smoothstep(1., .25, r + (n - .5) * .9);
    c *= .75 + .5 * n;
  } else if (vK < 3.5)
    a = vC.a * soft * smoothstep(1., .4, r);
  else {
    a = smoothstep(1., .2, r) * vC.a * soft;
    o = vec4(vC.rgb * a, 0.);
    return;
  }
  if (a < .003) discard;
  o = vec4(c * a, a);
}
