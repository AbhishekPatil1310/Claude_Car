#version 320 es
#include "common.glsl"
uniform sampler2DArray uMatA;
#include "sky.glsl"
// uMode 0: capture the dome into a cube face. 1: GGX prefilter. 2: cosine irradiance.
in vec2 vUV;
out vec4 o;
uniform int uFace, uMode;
uniform float uRough;
uniform samplerCube uEnv;
vec3 faceDir(vec2 uv, int f) {
  vec2 p = uv * 2. - 1.;
  vec3 d = f == 0   ? vec3(1, -p.y, -p.x)
           : f == 1 ? vec3(-1, -p.y, p.x)
           : f == 2 ? vec3(p.x, 1, p.y)
           : f == 3 ? vec3(p.x, -1, -p.y)
           : f == 4 ? vec3(p.x, -p.y, 1)
                    : vec3(-p.x, -p.y, -1);
  return normalize(d);
}
void main() {
  vec3 N = faceDir(vUV, uFace);
  if (uMode == 0) {
    vec3 c = min(skyColor(N, 5, .5), vec3(60.));
    if (N.y < 0.) {
      vec3 g = mix(vec3(.10, .10, .06), vec3(.7), uWeather.y) *
               (skyBase(vec3(0, 1, 0)) + uSunCol.rgb * max(uSunDir.y, 0.) * .3);
      c = mix(c, g, smoothstep(0., -.12, N.y));
    }
    o = vec4(c, 1.);
    return;
  }
  vec3 up = abs(N.y) < .99 ? vec3(0, 1, 0) : vec3(1, 0, 0), T = normalize(cross(up, N)), B = cross(N, T),
       c = vec3(0);
  float w = 0.;
  int n = uMode == 1 ? 40 : 96;
  for (int i = 0; i < n; i++) {
    vec2 x = vec2((float(i) + .5) / float(n), fract(float(i) * .61803399));
    float ph = 2. * PI * x.y;
    if (uMode == 1) {
      float a = uRough * uRough, ct = sqrt((1. - x.x) / (1. + (a * a - 1.) * x.x)), st = sqrt(1. - ct * ct);
      vec3 H = T * cos(ph) * st + B * sin(ph) * st + N * ct, L = reflect(-N, H);
      float nl = dot(N, L);
      if (nl > 0.) {
        c += min(textureLod(uEnv, L, 1. + uRough * 3.).rgb, vec3(30.)) * nl;
        w += nl;
      }
    } else {
      float st = sqrt(x.x);
      vec3 L = T * cos(ph) * st + B * sin(ph) * st + N * sqrt(1. - x.x);
      c += min(textureLod(uEnv, L, 3.).rgb, vec3(12.));
      w += 1.;
    }
  }
  o = vec4(c / max(w, 1e-3) * (uMode == 2 ? 1. : 1.), 1.);
}
