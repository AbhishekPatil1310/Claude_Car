#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
namespace cr {
/// Fixed worker pool used for terrain/scatter generation. Jobs never touch GL.
class JobPool {
  std::vector<std::thread> t_;
  std::deque<std::function<void()>> q_;
  std::mutex m_;
  std::condition_variable cv_;
  bool stop_ = false;

 public:
  explicit JobPool(int n) {
    for (int i = 0; i < n; i++)
      t_.emplace_back([this] {
        for (;;) {
          std::function<void()> j;
          {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return stop_ || !q_.empty(); });
            if (stop_) return;
            j = std::move(q_.front());
            q_.pop_front();
          }
          j();
        }
      });
  }
  ~JobPool() {
    {
      std::lock_guard<std::mutex> l(m_);
      stop_ = true;
    }
    cv_.notify_all();
    for (auto& t : t_) t.join();
  }
  void push(std::function<void()> f) {
    {
      std::lock_guard<std::mutex> l(m_);
      q_.push_back(std::move(f));
    }
    cv_.notify_one();
  }
};
}  // namespace cr
