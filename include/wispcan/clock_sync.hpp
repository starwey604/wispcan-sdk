#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
namespace wispcan {
class TimestampUnwrapper {
  uint64_t last_{};
  bool initialized_{};

public:
  // Place a possibly delayed RPC or frame in the nearest observed epoch,
  // without moving the forward-only watermark backwards.
  uint64_t timestamp(uint32_t us) {
    if (!initialized_)
      return unwrap(us);
    auto anchor = unwrap(us);
    if (uint32_t(anchor) == us)
      return anchor;
    uint32_t age = uint32_t(anchor) - us;
    return age <= anchor ? anchor - age : 0;
  }
  uint64_t unwrap(uint32_t us) {
    if (!initialized_) {
      initialized_ = true;
      return last_ = us;
    }
    // Advance only for forward modular distances (sample at least once per
    // half-wrap).
    uint32_t delta = us - uint32_t(last_);
    if (delta < 0x80000000u)
      last_ += delta;
    return last_;
  }
};
class ClockEstimator {
  struct Point {
    uint64_t x;
    int64_t y;
  };
  std::array<Point, 32> points_{};
  size_t count_{}, next_{};
  double slope_{1}, mean_x_{}, mean_y_{}, rms_{};
  bool locked_{};

public:
  void add_sample(uint64_t x, int64_t y) {
    points_[next_] = {x, y};
    next_ = (next_ + 1) % 32;
    count_ = std::min(count_ + 1, size_t(32));
    auto min_x = x, max_x = x;
    mean_x_ = mean_y_ = 0;
    for (size_t i = 0; i < count_; ++i) {
      min_x = std::min(min_x, points_[i].x);
      max_x = std::max(max_x, points_[i].x);
      mean_x_ += double(points_[i].x) / count_;
      mean_y_ += double(points_[i].y) / count_;
    }
    double xx = 0, xy = 0;
    for (size_t i = 0; i < count_; ++i) {
      auto dx = points_[i].x - mean_x_;
      xx += dx * dx;
      xy += dx * (points_[i].y - mean_y_);
    }
    // Over short baselines USB jitter dominates drift. A unit slope through
    // the centroid fits only the mean host-minus-device offset.
    bool fit_drift = max_x - min_x >= 500'000;
    locked_ = max_x != min_x && (!fit_drift || (xx > 0 && xy > 0));
    slope_ = fit_drift && locked_ ? xy / xx : 1;
    double ss = 0;
    for (size_t i = 0; i < count_; ++i) {
      auto e = (points_[i].y - mean_y_) - slope_ * (points_[i].x - mean_x_);
      ss += e * e;
    }
    rms_ = std::sqrt(ss / count_);
  }
  bool has_lock() const { return locked_; }
  size_t sample_count() const { return count_; }
  double slope_ppm() const { return (slope_ - 1) * 1e6; }
  double rms_error_us() const { return rms_; }
  uint64_t host_to_device_us(int64_t y) const {
    if (!locked_)
      throw std::logic_error("Clock needs two distinct samples");
    double x = std::round(mean_x_ + (y - mean_y_) / slope_);
    if (!(x >= 0 && x < 0x1p64))
      throw std::out_of_range("Host time outside device timeline");
    return static_cast<uint64_t>(x);
  }
  int64_t device_to_host_us(uint64_t x) const {
    if (!locked_)
      throw std::logic_error("Clock needs two distinct samples");
    return std::llround(mean_y_ + slope_ * (x - mean_x_));
  }
};
} // namespace wispcan
