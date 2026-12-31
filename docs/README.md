# wispcan-sdk Documentation

Host SDK for WispCAN USB adapters, generic gs_usb adapters, and Linux SocketCAN links across C++23, C11, and Python.

## Getting Started

- [Installation](installation.md) — Build from source, install the CMake package, or install the Python extension.
- [Platform Setup](platform-setup.md) — Configure Linux udev rules, SocketCAN links, and Windows WinUSB drivers.
- [Python Quickstart](quickstart-python.md) — Enumerate, open, configure, send, receive, and run a batch exchange in Python.
- [C++ Quickstart](quickstart-cpp.md) — Use `WispDevice` in C++23 and inject `IBackend` for offline tests.
- [C Quickstart](quickstart-c.md) — Use the C11 ABI (`wispcan_c.h`), status checks, and `wisp_last_error()`.

## Backends and Concepts

- [Backends](backends.md) — Compare WispNative, WispCAN gs_usb, generic gs_usb, and SocketCAN capabilities and selection order.
- [Batch Exchange](concepts/exchange.md) — Arm-before-write semantics, counting rules, partial timeouts, and shared-bus filtering.
- [Bit Timing and Timeouts](concepts/timing.md) — Sample point defaults, 40 MHz time quanta, and receive vs. transport timeouts.
- [Clock Synchronization](concepts/clock-sync.md) — Device timestamps, `sync_clock()` regression, drift threshold, and 32-bit timer unwrapping.
- [Threading and Callbacks](concepts/threading.md) — Reader thread dispatch, callback constraints, Python context managers, and error surfacing.
- [Hardware Filters](concepts/filters.md) — Global filter policy, standard and extended tables, and range updates.
- [Periodic Scheduling and Watchdog](concepts/scheduling.md) — Device-side TX slots, failsafe frames, and stream watchdog timeouts.
- [Firmware OTA Updates](concepts/ota.md) — Flash signed MCUboot `.bin` images, reboot, confirm test swaps, and validate images.

## Reference and Examples

- [API Overview](api.md) — Guided map of C++ types, Python names, and C11 function groups with header links.
- [Troubleshooting](troubleshooting.md) — Diagnose busy interfaces, permissions, alias errors, timeouts, and Windows driver issues.
- [Examples](../examples/README.md) — Build and run the Python loopback quickstart and the C++ 1 kHz motor loop.
