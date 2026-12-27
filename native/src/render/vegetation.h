#pragma once
#include "../world/world.h"
#include "gl.h"
namespace cr {
constexpr vec2 kImpSize[3] = {
    {6.2f, 14.2f}, {6.6f, 15.2f}, {7.0f, 11.2f}};  // keep in sync with impostor.vert
struct Vegetation {
  Mesh tree[4][2];  // spruce, pine, birch, bush x LOD
  Mesh rock[2], grass;
  GLuint leaf = 0, impA = 0, impN = 0;
  void build();  // procedural meshes + leaf cards
  void bakeImpostors(const Program& p);
};
/// Adds the per-instance stream (32-byte Scatter) to a mesh VAO.
void bindInstances(GLuint vbo, size_t offset);
}  // namespace cr
