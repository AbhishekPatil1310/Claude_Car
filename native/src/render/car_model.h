#pragma once
#include "gl.h"
namespace cr {
/// Sub-assemblies that move independently. Wheel parts are modelled around
/// their own hub; the same left/right pair is used front and rear.
enum class CarPart : uint8_t { Body, Steering, WheelL, BrakeL, WheelR, BrakeR, Count };
enum class CarMat : uint8_t { Plain, Paint, PaintDark, Glass, Tyre, Head, Brake, Signal, Dash, Mirror };
struct CarDraw {
  CarPart part;
  CarMat kind;
  vec3 base;
  float metal, rough, coat;
  GLuint baseTex, normTex;
  vec2 normScale;
  float normStrength, baseMode;
  int first, count;
};
struct CarModel {
  GLuint vao = 0, vbo = 0, ibo = 0, ao = 0, white = 0;
  std::vector<CarDraw> draws;
  mat4 steeringBase;
  bool load(const std::string& glb, std::string& error);
};
}  // namespace cr
