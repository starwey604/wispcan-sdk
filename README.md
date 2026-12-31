# wispcan-sdk

`wispcan-sdk` is a cross-platform host SDK for CAN and CAN FD adapters in
C++23, with a C11 ABI and Python bindings.

On WispNative adapters it packs an entire control cycle into 512-byte USB
Bulk transfers, flushes replies as soon as the expected count arrives, and
separates TX completions from RX frames. The same API also talks to gs_usb
and Linux SocketCAN adapters.

## Capabilities

| Capability | WispNative | WispCAN gs_usb | Generic gs_usb | Linux SocketCAN |
| --- | --- | --- | --- | --- |
| CAN FD / BRS | Yes | Yes | Adapter-dependent | Controller-dependent |
| Batched `exchange` | Hardware flush hint | Host wait | Host wait | Host wait |
| Hardware filters | Yes | No | No | OS-level |
| TX tags & exact ACKs | Yes | No | No | No |
| Device clock sync | Yes | Yes | No | No |
| Hardware periodic TX & OTA | Yes | Yes (IF1) | No | No |

See [docs/backends.md](docs/backends.md) for the full comparison.

## Quick example

### Python

```python
import wispcan as w

for adapter in w.enumerate(probe_aliases=True):
    print(adapter.id, adapter.kind, adapter.alias)

with w.WispDevice.open_by_alias("bench") as dev:
    dev.configure(w.BitrateConfig())  # 1 Mbit/s nominal, 5 Mbit/s data
    dev.start(w.CanMode.Fd | w.CanMode.Loopback)
    replies = dev.exchange([w.CanFrame(0x201, bytes(8))], expect_rx=1, timeout_us=2000)
    if replies:
        print(hex(replies[0].id), replies[0].data)
```

### C++23

```cpp
#include <wispcan/device.hpp>

auto dev = wispcan::WispDevice::open_first();
dev->configure();  // 1 Mbit/s nominal, 5 Mbit/s data
dev->start(wispcan::CanMode::Fd | wispcan::CanMode::Loopback);
wispcan::CanFrame tx{.id = 0x201, .len = 8, .fd = true, .brs = true};
auto replies = dev->exchange({&tx, 1}, 1, 2000);
dev->stop();
```

## Installation

Prebuilt PyPI wheels are planned. For now, build from source with CMake
3.24+, a C++23 compiler, libusb, and the Astrial, Wirelink, and WLC
dependencies (see [docs/installation.md](docs/installation.md) for layout
and options):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Install the C/C++ package or the Python extension:

```sh
cmake --install build --prefix "$PWD/build/prefix"
python3 -m pip install .
```

All tests use in-memory backends and run without hardware. For physical USB
adapters on Linux and Windows, configure permissions or WinUSB first as
described in [docs/platform-setup.md](docs/platform-setup.md).

## Documentation

- [Documentation index](docs/README.md)
- [Installation and embedding](docs/installation.md) · [Platform setup (udev / WinUSB)](docs/platform-setup.md)
- Quickstarts: [Python](docs/quickstart-python.md) · [C++23](docs/quickstart-cpp.md) · [C11](docs/quickstart-c.md)
- [Backends comparison](docs/backends.md) · [API overview](docs/api.md) · [Troubleshooting](docs/troubleshooting.md)
- Concepts: [Exchange](docs/concepts/exchange.md) · [Timing](docs/concepts/timing.md) · [Clock sync](docs/concepts/clock-sync.md) · [Threading](docs/concepts/threading.md) · [Filters](docs/concepts/filters.md) · [Scheduling & watchdog](docs/concepts/scheduling.md) · [OTA](docs/concepts/ota.md)
- [Examples](examples/README.md)

## Related projects

- [Canopy](https://github.com/starwey604/canopy) — GTKmm 4 CAN workbench using `wispcan-sdk`

## License

Licensed under the [Apache License 2.0](LICENSE). See
[CHANGELOG.md](CHANGELOG.md) for release history.
