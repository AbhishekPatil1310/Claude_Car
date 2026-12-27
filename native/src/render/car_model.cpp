#define CGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "car_model.h"
#include <cgltf.h>
#include <map>
#include <stb_image.h>
namespace cr {
struct V {
  float p[3], n[3], uv[4];
};
static bool starts(const char* s, const char* p) {
  return s && std::strncmp(s, p, std::strlen(p)) == 0;
}
bool CarModel::load(const std::string& path, std::string& err) {
  cgltf_options o{};
  cgltf_data* d = nullptr;
  if (cgltf_parse_file(&o, path.c_str(), &d) != cgltf_result_success ||
      cgltf_load_buffers(&o, d, path.c_str()) != cgltf_result_success ||
      cgltf_validate(d) != cgltf_result_success) {
    err += "cannot load " + path + "\n";
    if (d) cgltf_free(d);
    return false;
  }
  uint8_t w[4] = {255, 255, 255, 255};
  glGenTextures(1, &white);
  glBindTexture(GL_TEXTURE_2D, white);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  std::map<const cgltf_image*, GLuint> cache;
  auto tex = [&](const cgltf_texture_view& v, bool srgb) -> GLuint {
    if (!v.texture || !v.texture->image || !v.texture->image->buffer_view) return 0;
    auto it = cache.find(v.texture->image);
    if (it != cache.end()) return it->second;
    const cgltf_buffer_view* b = v.texture->image->buffer_view;
    int x, y, n;
    uint8_t* px = stbi_load_from_memory(static_cast<const uint8_t*>(b->buffer->data) + b->offset,
                                        int(b->size), &x, &y, &n, 4);
    if (!px) return cache[v.texture->image] = 0;
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, x, y, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, 8);
    stbi_image_free(px);
    return cache[v.texture->image] = t;
  };
  std::map<std::pair<int, const cgltf_material*>, std::pair<std::vector<V>, std::vector<uint32_t>>> buckets;
  mat4 zup;
  {
    float m[16] = {1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1};
    std::memcpy(zup.m, m, sizeof m);
  }
  for (size_t i = 0; i < d->nodes_count; i++) {
    const cgltf_node* n = &d->nodes[i];
    if (!n->mesh) continue;
    CarPart part = CarPart::Body;
    mat4 xf;
    bool skip = false;
    const cgltf_node *wheel = nullptr, *steer = nullptr;
    for (const cgltf_node* p = n; p; p = p->parent) {
      if (starts(p->name, "Wheel") && p->parent && !starts(p->parent->name, "Wheel")) wheel = p;
      if (starts(p->name, "InteriorSteeringCylinder")) steer = p;
    }
    if (starts(n->name, "Part:")) {  // our own models are already split and in game space
      static const char* const names[] = {"Body", "Steering", "WheelL", "BrakeL", "WheelR", "BrakeR"};
      for (int k = 0; k < int(CarPart::Count); k++)
        if (std::strcmp(n->name + 5, names[k]) == 0) part = CarPart(k);
      if (part == CarPart::Steering) cgltf_node_transform_world(n, steeringBase.m);
    } else if (wheel) {  // drop the display pose (steer + spin) baked into the wheel node
      if (starts(wheel->name, "WheelRear")) continue;
      bool left = std::strcmp(wheel->name, "WheelFrontL") == 0,
           pad = n->name && std::strstr(n->name, "BrakePad");
      part = left ? (pad ? CarPart::BrakeL : CarPart::WheelL) : (pad ? CarPart::BrakeR : CarPart::WheelR);
      xf = mat4{};
      for (const cgltf_node* p = n; p != wheel; p = p->parent) {
        mat4 l;
        cgltf_node_transform_local(p, l.m);
        xf = l * xf;
      }
      xf = zup * xf;
    } else if (steer) {
      mat4 a, b;
      cgltf_node_transform_world(n, a.m);
      cgltf_node_transform_world(steer, b.m);
      steeringBase = b;
      part = CarPart::Steering;
      xf = inverse(b) * a;
    } else
      cgltf_node_transform_world(n, xf.m);
    if (skip) continue;
    for (size_t k = 0; k < n->mesh->primitives_count; k++) {
      const cgltf_primitive& p = n->mesh->primitives[k];
      const cgltf_accessor *P = nullptr, *N = nullptr, *U0 = nullptr, *U1 = nullptr;
      for (size_t a = 0; a < p.attributes_count; a++) {
        auto& at = p.attributes[a];
        if (at.type == cgltf_attribute_type_position)
          P = at.data;
        else if (at.type == cgltf_attribute_type_normal)
          N = at.data;
        else if (at.type == cgltf_attribute_type_texcoord)
          (at.index ? U1 : U0) = at.data;
      }
      if (!P || !N || !p.indices) continue;
      auto& bk = buckets[{int(part), p.material}];
      uint32_t base = uint32_t(bk.first.size());
      for (size_t v = 0; v < P->count; v++) {
        V q{};
        vec3 a, b;
        cgltf_accessor_read_float(P, v, &a.x, 3);
        cgltf_accessor_read_float(N, v, &b.x, 3);
        a = xformPoint(xf, a);
        b = normalize(xformDir(xf, b));
        std::memcpy(q.p, &a, 12);
        std::memcpy(q.n, &b, 12);
        if (U0) cgltf_accessor_read_float(U0, v, q.uv, 2);
        if (U1)
          cgltf_accessor_read_float(U1, v, q.uv + 2, 2);
        else
          q.uv[2] = q.uv[3] = -1;
        bk.first.push_back(q);
      }
      for (size_t v = 0; v < p.indices->count; v++)
        bk.second.push_back(base + uint32_t(cgltf_accessor_read_index(p.indices, v)));
    }
  }
  std::vector<V> verts;
  std::vector<uint32_t> idx;
  for (auto& [key, geo] : buckets) {
    const cgltf_material* m = key.second;
    const auto& pbr = m->pbr_metallic_roughness;
    CarDraw c{};
    c.part = CarPart(key.first);
    c.base = {pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2]};
    c.metal = pbr.metallic_factor;
    c.rough = pbr.roughness_factor;
    c.coat = m->has_clearcoat ? m->clearcoat.clearcoat_factor : 0;
    c.kind = CarMat::Plain;
    const char* nm = m->name;
    if (starts(nm, "Glass"))
      c.kind = CarMat::Glass;
    else if (starts(nm, "Paint 1"))
      c.kind = CarMat::Paint;
    else if (starts(nm, "Paint 2"))
      c.kind = CarMat::PaintDark;
    else if (starts(nm, "Tire"))
      c.kind = CarMat::Tyre;
    else if (starts(nm, "Headlight"))
      c.kind = CarMat::Head;
    else if (starts(nm, "Brakelight"))
      c.kind = CarMat::Brake;
    else if (starts(nm, "Signallight"))
      c.kind = CarMat::Signal;
    else if (starts(nm, "Dashboard"))
      c.kind = CarMat::Dash;
    else if (starts(nm, "Mirror"))
      c.kind = CarMat::Mirror;
    c.baseTex = c.normTex = white;
    // The shared logo sheet (emissive map / licence plate) is Khronos-branded and
    // excluded from the CC-BY licence, so it is deliberately never loaded.
    if (GLuint t = starts(nm, "License") ? 0 : tex(pbr.base_color_texture, true)) {
      c.baseTex = t;
      c.baseMode = starts(nm, "Disc") ? 2.f : 1.f;
    }
    if (starts(nm, "License")) c.base = {.55f, .55f, .52f};
    if (c.kind == CarMat::Dash)
      if (GLuint t = tex(m->emissive_texture, true)) {
        c.baseTex = t;
        c.baseMode = 1;
        c.base = {1, .26f, .02f};
      }
    if (GLuint t = tex(m->normal_texture, false)) {
      c.normTex = t;
      c.normStrength = m->normal_texture.scale;
      c.normScale = m->normal_texture.has_transform
                        ? vec2{m->normal_texture.transform.scale[0], m->normal_texture.transform.scale[1]}
                        : vec2{1, 1};
    }
    if (!ao) ao = tex(m->occlusion_texture, false);
    c.first = int(idx.size());
    c.count = int(geo.second.size());
    uint32_t base = uint32_t(verts.size());
    verts.insert(verts.end(), geo.first.begin(), geo.first.end());
    for (uint32_t i : geo.second) idx.push_back(base + i);
    draws.push_back(c);
  }
  cgltf_free(d);
  if (!ao) {  // vertex occlusion travels in uv1.x; a ramp turns the lookup into identity
    uint8_t ramp[256];
    for (int i = 0; i < 256; i++) ramp[i] = uint8_t(i);
    glGenTextures(1, &ao);
    glBindTexture(GL_TEXTURE_2D, ao);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, 1, 0, GL_RED, GL_UNSIGNED_BYTE, ramp);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  }
  Mesh me =
      makeMesh(verts.data(), verts.size() * sizeof(V), sizeof(V),
               {{0, 3, GL_FLOAT, false, 0}, {1, 3, GL_FLOAT, false, 12}, {2, 4, GL_FLOAT, false, 24}}, idx);
  vao = me.vao;
  vbo = me.vbo;
  ibo = me.ibo;
  return true;
}
}  // namespace cr
