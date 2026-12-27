#version 320 es
precision highp float;
in vec4 vP, vD;
out vec4 o;  // r press depth (m), g berm height, b rubber, a churned soil
// Stamps one tyre print: contact patch pressed in, tread lugs left proud, and
// displaced material heaped up as berms on both sides. Blended with MAX.
void main() {
  float a = vP.z * 1.45, x = abs(a), s = vP.w, in1 = smoothstep(1.02, .90, x), V = fract(s * 9. + x * .8),
        lug = smoothstep(.10, .22, V) * smoothstep(.78, .66, V),
        rib = smoothstep(.05, .10, abs(x - .33)) * smoothstep(.02, .06, x), tread = mix(.55, 1., lug * rib);
  float berm = smoothstep(.95, 1.10, x) * smoothstep(1.45, 1.18, x) * (.8 + .2 * sin(s * 23.));
  o = vec4(vD.x * in1 * tread, vD.x * .55 * berm, vD.y * in1 * mix(.6, 1., rib), vD.z * in1);
}
