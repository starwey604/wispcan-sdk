# Changelog

All notable changes to `wispcan-sdk` are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project
uses [Semantic Versioning](https://semver.org).

## [Unreleased]

## [0.1.0] - Unreleased

First public release.

### Added

- C++23 `WispDevice` API with WispNative, gs_usb, and Linux SocketCAN
  backends, plus an injectable `IBackend` interface for offline testing.
- C11 ABI (`wispcan_c.h`) and pybind11 Python extension (`wispcan`).
- Batched `send_batch`, `receive_batch`, and `exchange` over 512-byte
  WispNative Bulk transfers with expected-RX flush hints.
- Hardware filter table configuration (`set_filters`, `update_filter_range`),
  device clock synchronization (`sync_clock`), periodic TX slot scheduling,
  watchdog configuration, and signed firmware OTA (`ota_flash`, `ota_confirm`,
  `reboot`).
- 1 kHz loopback examples in Python (`py_quickstart.py`) and C++
  (`cpp_motor_loop_1khz.cpp`).

[Unreleased]: https://github.com/starwey604/wispcan-sdk/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/starwey604/wispcan-sdk/releases/tag/v0.1.0
