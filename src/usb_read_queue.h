#pragma once
#include "usb_transport.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <new>
#include <span>
#include <utility>

namespace wispcan {
class UsbReadQueue {
  mutable std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<std::vector<uint8_t>> packets_;
  uint64_t drops_{};
  bool gone_{}, cancelled_{};

public:
  static constexpr size_t capacity = 4096;

  void push(std::span<const uint8_t> bytes) {
    std::lock_guard lock(mutex_);
    if (gone_ || cancelled_)
      return;
    if (packets_.size() == capacity) {
      ++drops_;
      return;
    }
    try {
      packets_.emplace_back(bytes.begin(), bytes.end());
    } catch (const std::bad_alloc &) {
      // Never unwind an allocation failure through the USB event thread.
      ++drops_;
      return;
    }
    cv_.notify_one();
  }
  int read(uint8_t *data, int length, uint32_t timeout_ms) {
    if (!data || length < 0)
      return IoError;
    std::unique_lock lock(mutex_);
    auto ready = [&] { return gone_ || cancelled_ || !packets_.empty(); };
    if (!timeout_ms)
      cv_.wait(lock, ready);
    else if (!cv_.wait_for(lock, std::chrono::milliseconds{timeout_ms}, ready))
      return Timeout;
    if (gone_)
      return Disconnected;
    if (cancelled_)
      return Cancelled;
    const auto &packet = packets_.front();
    // Let GsUsbClient reject oversized transfers instead of decoding a
    // truncated frame.
    const auto size = packet.size();
    std::copy_n(packet.begin(), std::min(size, size_t(length)), data);
    packets_.pop_front();
    return int(size);
  }
  uint64_t take_drops() {
    std::lock_guard lock(mutex_);
    return std::exchange(drops_, 0);
  }
  bool is_open() const {
    std::lock_guard lock(mutex_);
    return !gone_;
  }
  void cancel() {
    std::lock_guard lock(mutex_);
    cancelled_ = true;
    cv_.notify_all();
  }
  void disconnect() {
    std::lock_guard lock(mutex_);
    gone_ = true;
    cv_.notify_all();
  }
};
} // namespace wispcan
