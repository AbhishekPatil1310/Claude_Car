#include "gl.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
namespace cr {
std::string ShaderLibrary::load(const std::string& f, int depth) {
  std::ifstream in(dir + "/" + f);
  if (!in) {
    error += "missing shader " + f + "\n";
    return "";
  }
  std::ostringstream o;
  std::string l;
  while (std::getline(in, l)) {
    if (depth < 4 && l.compare(0, 9, "#include ") == 0) {
      size_t a = l.find('"'), b = l.rfind('"');
      o << load(l.substr(a + 1, b - a - 1), depth + 1) << "\n";
    } else
      o << l << "\n";
  }
  return o.str();
}
GLuint ShaderLibrary::compile(GLenum t, const std::string& f, const std::vector<std::string>& defs) {
  std::string s = load(f), d;
  for (auto& x : defs) d += "#define " + x + "\n";
  size_t nl = s.find('\n');
  if (nl == std::string::npos) return 0;
  s.insert(nl + 1, d);
  GLuint id = glCreateShader(t);
  const char* p = s.c_str();
  glShaderSource(id, 1, &p, nullptr);
  glCompileShader(id);
  GLint ok;
  glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetShaderInfoLog(id, sizeof log, nullptr, log);
    error += f + ":\n" + log + "\n";
    glDeleteShader(id);
    return 0;
  }
  return id;
}
Program ShaderLibrary::build(const std::string& v, const std::string& f,
                             const std::vector<std::string>& defs) {
  auto t0 = std::chrono::steady_clock::now();
  Program p;
  GLuint a = compile(GL_VERTEX_SHADER, v, defs), b = compile(GL_FRAGMENT_SHADER, f, defs);
  if (!a || !b) {
    if (a) glDeleteShader(a);
    if (b) glDeleteShader(b);
    return p;
  }
  GLuint id = glCreateProgram();
  glAttachShader(id, a);
  glAttachShader(id, b);
  glLinkProgram(id);
  glDeleteShader(a);
  glDeleteShader(b);
  GLint ok;
  glGetProgramiv(id, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetProgramInfoLog(id, sizeof log, nullptr, log);
    error += v + "+" + f + ":\n" + log + "\n";
    glDeleteProgram(id);
    return p;
  }
  p.id = id;
  glUseProgram(id);
  GLint n;
  glGetProgramiv(id, GL_ACTIVE_UNIFORMS, &n);
  static const std::unordered_map<std::string, int> units = {{"uMatA", U_MATA},
                                                             {"uMatB", U_MATB},
                                                             {"uRutMap", U_RUT},
                                                             {"uShadowCmp", U_SHCMP},
                                                             {"uShadowRaw", U_SHRAW},
                                                             {"uEnv", U_ENV},
                                                             {"uIrr", U_IRR},
                                                             {"uTopMap", U_TOP},
                                                             {"uPlanar", U_PLANAR},
                                                             {"uSkyLut", U_SKY},
                                                             {"uBaseMap", U_A},
                                                             {"uNormMap", U_B},
                                                             {"uAoMap", U_C},
                                                             {"uLeaf", U_D},
                                                             {"uImpA", U_A},
                                                             {"uImpN", U_B},
                                                             {"uG0", U_A},
                                                             {"uG1", U_B},
                                                             {"uG2", U_C},
                                                             {"uDepth", U_D},
                                                             {"uSsao", U_E},
                                                             {"uScene", U_A},
                                                             {"uLin", U_E},
                                                             {"uTex", U_A},
                                                             {"uVol", U_F},
                                                             {"uCur", U_A},
                                                             {"uHist", U_B},
                                                             {"uVel", U_C},
                                                             {"uTile", U_E},
                                                             {"uShim", U_F},
                                                             {"uPrev", U_B},
                                                             {"uBloom", U_B},
                                                             {"uExpTex", U_C},
                                                             {"uLut", U_F}};
  for (int i = 0; i < n; i++) {
    char nm[128];
    GLint sz;
    GLenum ty;
    glGetActiveUniform(id, i, sizeof nm, nullptr, &sz, &ty, nm);
    std::string s = nm;
    size_t br = s.find('[');
    if (br != std::string::npos) s.resize(br);
    GLint l = glGetUniformLocation(id, nm);
    if (l < 0) continue;
    p.loc[s] = l;
    auto it = units.find(s);
    if (it != units.end()) glUniform1i(l, it->second);
  }
  if (getenv("CR_TIME_SHADERS"))
    fprintf(stderr, "%7.0f ms  %s %s\n",
            std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count(),
            f.c_str(), defs.empty() ? "" : defs.back().c_str());
  return p;
}
GLuint makeTex(GLenum target, GLenum fmt, int w, int h, int layers, int levels, GLenum filter, GLenum wrap) {
  GLuint t;
  glGenTextures(1, &t);
  glBindTexture(target, t);
  if (target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_3D)
    glTexStorage3D(target, levels, fmt, w, h, layers);
  else
    glTexStorage2D(target, levels, fmt, w, h);
  glTexParameteri(target, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(target, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : filter);
  glTexParameteri(target, GL_TEXTURE_WRAP_S, wrap);
  glTexParameteri(target, GL_TEXTURE_WRAP_T, wrap);
  glTexParameteri(target, GL_TEXTURE_WRAP_R, wrap);
  return t;
}
GLuint makeFbo(std::initializer_list<GLuint> c, GLuint depth) {
  GLuint f;
  glGenFramebuffers(1, &f);
  glBindFramebuffer(GL_FRAMEBUFFER, f);
  GLenum b[8];
  int n = 0;
  for (GLuint t : c) {
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + n, GL_TEXTURE_2D, t, 0);
    b[n] = GL_COLOR_ATTACHMENT0 + n;
    n++;
  }
  if (n)
    glDrawBuffers(n, b);
  else {
    GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
  }
  if (depth) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
  return f;
}
void bindTex(Unit u, GLenum target, GLuint t) {
  glActiveTexture(GL_TEXTURE0 + u);
  glBindTexture(target, t);
}
Mesh makeMesh(const void* v, size_t bytes, int stride, std::initializer_list<Attr> attrs,
              const std::vector<uint32_t>& idx) {
  Mesh m;
  glGenVertexArrays(1, &m.vao);
  glBindVertexArray(m.vao);
  glGenBuffers(1, &m.vbo);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, bytes, v, GL_STATIC_DRAW);
  for (auto& a : attrs) {
    glEnableVertexAttribArray(a.loc);
    glVertexAttribPointer(a.loc, a.n, a.type, a.norm, stride, (void*)(intptr_t)a.off);
  }
  if (!idx.empty()) {
    glGenBuffers(1, &m.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
    m.count = int(idx.size());
  }
  glBindVertexArray(0);
  return m;
}
}  // namespace cr
