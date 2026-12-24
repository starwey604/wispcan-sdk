#include "loop_backend.hpp"
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw std::runtime_error(#x);                                            \
  } while (0)
int main() {
  for (auto [rate, sp] : {std::pair{1000000, .875}, std::pair{5000000, .75}}) {
    auto t = compute_timing(40000000, rate, 0, rate == 5000000);
    auto tq = 1 + t.prop_seg + t.phase_seg1 + t.phase_seg2;
    CHECK(t.brp * tq * rate == 40000000 &&
          double(tq - t.phase_seg2) / tq == sp && t.sjw <= t.phase_seg2);
  }
  bool bad = false;
  try {
    compute_timing(40000000, 0, .75, false);
  } catch (const WispError &) {
    bad = true;
  }
  CHECK(bad);
  TimestampUnwrapper u;
  CHECK(u.unwrap(0xfffffff0) == 0xfffffff0u);
  CHECK(u.unwrap(12) == 0x10000000cULL);
  CHECK(u.unwrap(0xfffffffe) == 0x10000000cULL);
  CHECK(u.unwrap(20) == 0x100000014ULL);
  // A 45 ms burst with asymmetric EP0 delays must not masquerade as drift.
  ClockEstimator burst;
  for (int i = 0; i < 16; ++i) {
    auto x = i * 3000;
    burst.add_sample(x, 40000000000LL + x + (i < 8 ? -200 : 200));
  }
  CHECK(burst.has_lock() && burst.slope_ppm() == 0.0);
  CHECK(burst.device_to_host_us(45000) == 40000045000LL);
  CHECK(std::abs(burst.rms_error_us() - 200) < .001);

  ClockEstimator c;
  CHECK(!c.has_lock());
  for (int i = 0; i < 50; ++i) {
    c.add_sample(i * 20000, 40000000000LL + i * 20002);
    if (i == 24)
      CHECK(c.slope_ppm() == 0.0);
    if (i == 25) // Exactly 500 ms: enable drift fitting.
      CHECK(std::abs(c.slope_ppm() - 100) < .0001);
  }
  CHECK(c.sample_count() == 32 && c.has_lock() &&
        std::abs(c.slope_ppm() - 100) < .0001 && c.rms_error_us() < .001);
  CHECK(c.device_to_host_us(600000) == 40000600060LL);
  CHECK(c.host_to_device_us(40000600060LL) == 600000);
  WispDevice d(std::make_unique<Loop>());
  d.start();
  CanFrame a{.id = 11};
  d.send(a);
  CHECK(d.receive(100000)->id == 11);
  auto first = d.exchange({&a, 1}, 1, 100000);
  CHECK(first.size() == 1 && first[0].id == 11);
  auto partial = d.exchange({&a, 1}, 2, 30000);
  CHECK(partial.size() == 1);
  CHECK(!d.receive(0) && d.stats().rx_frames == 3);
  d.stop();
  d.start();
  d.close();
  bad = false;
  try {
    d.send(a);
  } catch (const WispError &) {
    bad = true;
  }
  CHECK(bad);
}
