#pragma once
#include "wispcan/device.hpp"
#include <chrono>
#include <mutex>
#include <thread>
using namespace wispcan;

namespace {
class Loop final : public IBackend {
  std::mutex mu;
  DecodedBatch next;

public:
  void start(const BitrateConfig &, CanMode) override {}
  void stop() override {}
  void send_batch(std::span<const CanFrame> f, const SendBatchOptions &o,
                  size_t limit) override {
    std::lock_guard g(mu);
    if (limit != 512 || (o.expect_rx && !o.expect_timeout_us))
      throw std::runtime_error("Invalid exchange options");
    for (auto frame : f)
      next.frames.push_back(frame);
  }
  bool read(DecodedBatch &d, unsigned) override {
    {
      std::lock_guard g(mu);
      if (!next.frames.empty()) {
        d = std::move(next);
        next = {};
        return true;
      }
    }
    std::this_thread::sleep_for(std::chrono::microseconds(100));
    return false;
  }
};
} // namespace
