// Bench protocol: 0x200+i requests a sample, 0x180+i returns feedback.
// Echo the last eight feedback bytes in the next request. Adapt IDs/payload
// to your motor controller before connecting a live bus.
#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>
#include <wispcan/device.hpp>
using namespace wispcan;
using namespace std::chrono;
int main(int argc, char **argv) try {
  int motors = 8, rounds = 1000;
  bool loopback = false;
  std::string alias;
  for (int i = 1; i < argc; ++i) {
    std::string key = argv[i];
    if (key == "--loopback")
      loopback = true;
    else if (i + 1 == argc)
      throw WispError("Missing option value");
    else if (key == "--motors")
      motors = std::stoi(argv[++i]);
    else if (key == "--rounds")
      rounds = std::stoi(argv[++i]);
    else if (key == "--alias")
      alias = argv[++i];
    else
      throw WispError("Unknown option: " + key);
  }
  if (motors < 1 || motors > 63 || rounds < 1)
    throw WispError("Use 1..63 motors and positive rounds");
  auto dev = alias.empty() ? WispDevice::open_first()
                           : WispDevice::open_by_alias(alias);
  uint32_t base = loopback ? 0x200 : 0x180;
  FilterTable filters;
  filters.policy = {FilterAction::Reject, FilterAction::Reject, true, true};
  filters.standard.push_back(
      {FilterMode::Range, FilterAction::Fifo0, base, base + motors - 1});
  dev->configure();
  dev->set_filters(filters);
  dev->sync_clock();
  dev->start(loopback ? CanMode::Fd | CanMode::Loopback : CanMode::Fd);
  std::vector<CanFrame> tx(motors);
  for (int i = 0; i < motors; ++i)
    tx[i] = {.id = uint32_t(0x200 + i), .len = 8, .fd = true, .brs = true};
  std::vector<double> latency;
  unsigned incomplete = 0;
  auto tick = steady_clock::now();
  for (int r = 0; r < rounds; ++r) {
    std::this_thread::sleep_until(tick);
    auto sent = steady_clock::now();
    auto feedback = dev->exchange(tx, uint8_t(motors), 2000);
    auto end = steady_clock::now();
    uint64_t seen = 0;
    for (auto &f : feedback)
      if (f.id >= base && f.id < base + motors && f.len == 8) {
        auto i = f.id - base;
        std::copy_n(f.data.begin(), 8, tx[i].data.begin());
        seen |= 1ULL << i;
      }
    if (seen == (1ULL << motors) - 1)
      latency.push_back(duration<double, std::micro>(end - sent).count());
    else
      ++incomplete;
    tick += milliseconds(1);
    if (tick < end)
      tick = end;
  }
  dev->stop();
  std::sort(latency.begin(), latency.end());
  std::cout << "Complete: " << latency.size() << "/" << rounds
            << "; incomplete: " << incomplete << "\n";
  if (!latency.empty()) {
    auto pct = [&](double p) {
      return latency[size_t(std::ceil(p * latency.size())) - 1];
    };
    std::cout << "RTT P50 " << pct(.5) << " us; P99 " << pct(.99) << " us\n";
  }
  return incomplete ? 2 : 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << "\n";
  return 1;
}
