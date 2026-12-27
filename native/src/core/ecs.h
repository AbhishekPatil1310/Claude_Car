// Tiny sparse-set ECS. Components live in dense arrays; systems iterate the
// smallest set. No virtual calls, no allocation once pools have warmed up.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
namespace cr {
using Entity = uint32_t;
constexpr Entity kNull = 0xffffffffu;
struct PoolBase {
  virtual ~PoolBase() = default;
  virtual void remove(Entity) = 0;
};
template <class T>
struct Pool : PoolBase {
  std::vector<uint32_t> sparse;
  std::vector<Entity> dense;
  std::vector<T> data;
  bool has(Entity e) const { return e < sparse.size() && sparse[e] != kNull; }
  T& add(Entity e, T v) {
    if (e >= sparse.size()) sparse.resize(e + 64, kNull);
    if (sparse[e] != kNull) return data[sparse[e]] = std::move(v);
    sparse[e] = uint32_t(dense.size());
    dense.push_back(e);
    data.push_back(std::move(v));
    return data.back();
  }
  T& get(Entity e) { return data[sparse[e]]; }
  void remove(Entity e) override {
    if (!has(e)) return;
    uint32_t i = sparse[e];
    Entity last = dense.back();
    dense[i] = last;
    data[i] = std::move(data.back());
    sparse[last] = i;
    sparse[e] = kNull;
    dense.pop_back();
    data.pop_back();
  }
};
class Registry {
  static uint32_t nextId() {
    static uint32_t n = 0;
    return n++;
  }
  template <class T>
  static uint32_t typeId() {
    static uint32_t id = nextId();
    return id;
  }
  std::vector<std::unique_ptr<PoolBase>> pools_;
  std::vector<Entity> free_;
  Entity next_ = 0;

 public:
  template <class T>
  Pool<T>& pool() {
    uint32_t id = typeId<T>();
    if (id >= pools_.size()) pools_.resize(id + 1);
    if (!pools_[id]) pools_[id] = std::make_unique<Pool<T>>();
    return static_cast<Pool<T>&>(*pools_[id]);
  }
  Entity create() {
    if (!free_.empty()) {
      Entity e = free_.back();
      free_.pop_back();
      return e;
    }
    return next_++;
  }
  void destroy(Entity e) {
    for (auto& p : pools_)
      if (p) p->remove(e);
    free_.push_back(e);
  }
  template <class T>
  T& add(Entity e, T v = {}) {
    return pool<T>().add(e, std::move(v));
  }
  template <class T>
  T& get(Entity e) {
    return pool<T>().get(e);
  }
  template <class T>
  bool has(Entity e) {
    return pool<T>().has(e);
  }
  /// each<A, B...>(fn(Entity, A&, B&...)): iterates A's dense array.
  template <class A, class... B, class F>
  void each(F&& fn) {
    auto& p = pool<A>();
    for (size_t i = 0; i < p.dense.size(); i++) {
      Entity e = p.dense[i];
      if ((pool<B>().has(e) && ...)) fn(e, p.data[i], pool<B>().get(e)...);
    }
  }
};
}  // namespace cr
