#include "wispcan/device.hpp"
#include <chrono>
#include <future>
#include <thread>

using namespace wispcan;
using namespace std::chrono_literals;

namespace {
class GatedBackend final : public IBackend {
public:
  std::promise<void> control_entered, release_control, exchange_sent;

  void start(const BitrateConfig &, CanMode) override {}
  void stop() override {}
  WispExtClient *control() override {
    control_entered.set_value();
    release_control.get_future().wait();
    return nullptr;
  }
  void send_batch(std::span<const CanFrame>, const SendBatchOptions &opts,
                  size_t) override {
    if (opts.expect_rx)
      exchange_sent.set_value();
  }
  bool read(DecodedBatch &, unsigned) override {
    std::this_thread::sleep_for(1ms);
    return false;
  }
};
} // namespace

int main() {
  auto backend = std::make_unique<GatedBackend>();
  auto &gate = *backend;
  WispDevice device(std::move(backend));
  device.start();
  auto diag = std::async(std::launch::async, [&] {
    try {
      device.link_diag();
    } catch (const WispError &) {
      // The fake has no EP0 client once the gate is released.
    }
  });
  gate.control_entered.get_future().wait();
  auto exchange = std::async(std::launch::async, [&] {
    CanFrame frame{.id = 1};
    device.send_batch({&frame, 1});
    return device.exchange({&frame, 1}, 1, 10'000'000);
  });
  auto sent = gate.exchange_sent.get_future().wait_for(2s);
  // stop must wait for EP0, but not for the ten-second exchange deadline.
  std::promise<void> stopping;
  auto stop = std::async(std::launch::async, [&] {
    stopping.set_value();
    device.stop();
  });
  stopping.get_future().wait();
  auto before_release = stop.wait_for(50ms);
  gate.release_control.set_value();
  diag.get();
  if (sent != std::future_status::ready)
    throw std::runtime_error("TX blocked behind link_diag");

  if (before_release == std::future_status::ready)
    throw std::runtime_error("stop overlapped link_diag");
  if (stop.wait_for(2s) != std::future_status::ready)
    throw std::runtime_error("exchange held lifecycle while waiting for RX");
  stop.get();
  if (!exchange.get().empty())
    throw std::runtime_error("unexpected exchange reply");
}
