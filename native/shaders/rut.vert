#version 320 es
layout(location = 0) in vec4 aP;
layout(location = 1) in vec4 aD;  // map uv, across -1..1, along m | depth, rubber, churn, cap
out vec4 vP, vD;
void main() {
  vP = aP;
  vD = aD;
  gl_Position = vec4(aP.xy * 2. - 1., 0., 1.);
}
