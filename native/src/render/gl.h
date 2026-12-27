// Thin GLES 3.2 helpers. All calls require the render thread's context.
#pragma once
#include <GLES3/gl32.h>
#include <GLES2/gl2ext.h>
#include <string>
#include <unordered_map>
#include <vector>
#include "../core/math.h"
namespace cr {
/// Fixed texture units. Sampler uniforms are bound to these once at link time,
/// so passes only bind textures and never touch sampler uniforms.
enum Unit {
  U_MATA,
  U_MATB,
  U_RUT,
  U_SHCMP,
  U_SHRAW,
  U_ENV,
  U_IRR,
  U_TOP,
  U_PLANAR,
  U_SKY,
  U_A,
  U_B,
  U_C,
  U_D,
  U_E,
  U_F
};

struct Program {
  GLuint id = 0;
  mutable std::unordered_map<std::string, GLint> loc;
  GLint at(const char* n) const {
    auto it = loc.find(n);
    return it != loc.end() ? it->second : -1;
  }
  void use() const { glUseProgram(id); }
  void f(const char* n, float a) const { glUniform1f(at(n), a); }
  void i(const char* n, int a) const { glUniform1i(at(n), a); }
  void v2(const char* n, float a, float b) const { glUniform2f(at(n), a, b); }
  void v3(const char* n, vec3 v) const { glUniform3f(at(n), v.x, v.y, v.z); }
  void v4(const char* n, float a, float b, float c, float d) const { glUniform4f(at(n), a, b, c, d); }
  void m(const char* n, const mat4& v) const { glUniformMatrix4fv(at(n), 1, GL_FALSE, v.m); }
};

class ShaderLibrary {
 public:
  std::string dir, error;
  /// Compiles vert+frag with #include support and extra #defines. On failure
  /// the returned program has id 0 and `error` holds the driver log.
  Program build(const std::string& vert, const std::string& frag, const std::vector<std::string>& defs = {});

 private:
  std::string load(const std::string& f, int depth = 0);
  GLuint compile(GLenum t, const std::string& f, const std::vector<std::string>& defs);
};

GLuint makeTex(GLenum target, GLenum fmt, int w, int h, int layers = 1, int levels = 1,
               GLenum filter = GL_LINEAR, GLenum wrap = GL_CLAMP_TO_EDGE);
GLuint makeFbo(std::initializer_list<GLuint> color, GLuint depth = 0);
void bindTex(Unit u, GLenum target, GLuint t);
struct Mesh {
  GLuint vao = 0, vbo = 0, ibo = 0;
  int count = 0;
};
struct Attr {
  int loc, n;
  GLenum type;
  bool norm;
  int off;
};
Mesh makeMesh(const void* v, size_t bytes, int stride, std::initializer_list<Attr> attrs,
              const std::vector<uint32_t>& idx);
}  // namespace cr
