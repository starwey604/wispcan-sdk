# C++ Quickstart

Enumerate adapters, configure CAN FD timing, run a batch exchange, and inject a mock `IBackend` for offline tests in C++23.

## Prerequisites

Install or build `wispcan-sdk` ([Installation](installation.md)) and link your target against `wispcan::wispcan`. Configure USB or SocketCAN access ([Platform Setup](platform-setup.md)).

## Enumerate, Configure, and Transfer Frames

Include `<wispcan/device.hpp>`. All C++ symbols live in `namespace wispcan`.

```cpp
#include <iostream>
#include <vector>
#include <wispcan/device.hpp>

int main() try {
  using namespace wispcan;

  for (const auto &a : WispDevice::enumerate(/*probe_aliases=*/true)) {
    std::cout << a.id << " alias=" << a.alias << "\n";
  }

  // Open by priority order, exact ID, or stored alias:
  // auto dev = WispDevice::open("usb://...");
  // auto dev = WispDevice::open_by_alias("bench");
  auto dev = WispDevice::open_first(/*prefer_native=*/true);

  BitrateConfig cfg; // 1 Mbit/s nominal, 5 Mbit/s data, FD enabled
  dev->configure(cfg);
  dev->start(CanMode::Fd | CanMode::Loopback);

  CanFrame tx{.id = 0x201, .len = 8, .fd = true, .brs = true};
  tx.data[0] = 0xAA;
  dev->send(tx);

  if (auto rx = dev->receive(/*timeout_us=*/2000)) {
    std::cout << "RX 0x" << std::hex << rx->id << std::dec
              << " len=" << int(rx->len) << "\n";
  }

  std::vector<CanFrame> batch{
      {.id = 0x201, .len = 8, .fd = true, .brs = true},
      {.id = 0x202, .len = 8, .fd = true, .brs = true},
  };
  auto replies = dev->exchange(batch, /*expect_rx=*/2, /*timeout_us=*/2000);
  std::cout << "Replies: " << replies.size() << "\n";

  dev->stop();
  dev->close(); // Also called automatically by ~WispDevice()
  return 0;
} catch (const wispcan::WispError &e) {
  std::cerr << "WispError (status " << e.status << "): " << e.what() << "\n";
  return 1;
}
```

`WispDevice::start()` with no arguments derives `CanMode` from `BitrateConfig` (`fd`, `loopback`, `listen_only`). When calling `start(CanMode)`, the `CanMode::Fd` flag must match `BitrateConfig::fd`.

## Error Handling

Failures throw `wispcan::WispError` (a subclass of `std::runtime_error`). Its `status` member holds `-1` for local SDK errors, a positive `WispStatus` code for firmware RPC rejections, or a negative Wirelink error code for transport failures.

Receive timeouts do not throw: `receive()` returns `std::nullopt`, `receive_batch()` returns an empty vector, and `exchange()` returns the partial batch received before `timeout_us`.

## Offline Testing with `IBackend` Injection

Construct `WispDevice` directly from a `std::unique_ptr<IBackend>` to test application logic without USB hardware:

```cpp
class FakeBackend final : public wispcan::IBackend {
public:
  void start(const wispcan::BitrateConfig &, wispcan::CanMode) override {}
  void stop() override {}
  void send_batch(std::span<const wispcan::CanFrame> frames,
                  const wispcan::SendBatchOptions &, size_t) override {
    // Store or validate outgoing frames.
  }
  bool read(wispcan::DecodedBatch &out, unsigned timeout_ms) override {
    // Populate out.frames / out.acks / out.events, or sleep and return false.
    return false;
  }
};

wispcan::WispDevice dev(std::make_unique<FakeBackend>());
```

`IBackend::read()` must return within `timeout_ms` so `stop()` can join the reader thread promptly. See `tests/loop_backend.hpp` for a complete loopback backend.
