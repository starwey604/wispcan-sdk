# Examples

Runnable Python and C++ examples demonstrating adapter discovery, hardware filters, clock sync, and 1 kHz CAN FD batch exchanges.

## Index

| File | Language | Description | Hardware Needed |
| --- | --- | --- | --- |
| [`py_quickstart.py`](py_quickstart.py) | Python | Enumerates adapters with alias probing, configures 1 Mbit/s / 5 Mbit/s CAN FD, installs a standard range filter (`0x200..0x207`), syncs the device clock, verifies single-frame loopback, and runs 1000 iterations of an 8-frame `exchange()` at 1 kHz. | One WispNative adapter (internal loopback; no external bus required). |
| [`cpp_motor_loop_1khz.cpp`](cpp_motor_loop_1khz.cpp) | C++23 | Runs a 1 kHz control loop over 1–63 simulated or bench motors using `exchange()`, checks all feedback IDs per round, counts incomplete cycles separately, and reports P50 and P99 round-trip latency in µs. | One WispNative adapter for `--loopback`, or a WispNative adapter connected to a bench CAN FD bus responding on `0x180 + i` to 8-byte requests on `0x200 + i`. |

## Run `py_quickstart.py`

Build or install the Python extension ([Installation](../docs/installation.md)) and configure USB permissions ([Platform Setup](../docs/platform-setup.md)):

```sh
# From a source build without pip install:
PYTHONPATH=build/python python3 examples/py_quickstart.py

# Or after pip install .:
python3 examples/py_quickstart.py
```

The script prints discovered adapter IDs and aliases, the `sync_clock()` RMS residual in µs, and the count of complete 8-frame exchanges out of 1000.

## Build and Run `cpp_motor_loop_1khz.cpp`

`WISPCAN_BUILD_EXAMPLES` is `ON` by default and compiles the `motor_loop` executable:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target motor_loop -j
```

Run in internal loopback mode on a single WispNative adapter:

```sh
./build/motor_loop --loopback --motors 8 --rounds 1000
```

### Command-Line Options

- `--loopback`: enable `CanMode::Loopback` and expect feedback on `0x200 + i` instead of `0x180 + i`.
- `--motors <1..63>`: number of frames per `exchange()` batch (default `8`).
- `--rounds <N>`: number of 1 ms control cycles to execute (default `1000`).
- `--alias <name>`: select a specific adapter via `WispDevice::open_by_alias()` instead of `open_first()`.

Exit status is `0` when all rounds complete with all expected feedback IDs, `2` when one or more rounds are incomplete, and `1` on an exception or invalid CLI argument. The 1 ms sleep period is a host scheduling target, not a real-time OS guarantee.

> [!CAUTION]
> Without `--loopback`, `cpp_motor_loop_1khz.cpp` transmits 8-byte requests to IDs `0x200 + i` and echoes the last 8 feedback bytes received from `0x180 + i`. Adapt the CAN IDs and payload format to your motor controller protocol before connecting a live bus.
