# wispcan-sdk

Send an entire CAN FD control cycle in one call. WispNative packs frames into 512-byte USB transfers, asks the adapter to flush after the expected replies, and reports TX completions separately from received frames. The same C++23 device API also speaks gs_usb and Linux SocketCAN. A C11 ABI and Python extension share the implementation.

## Build and run the offline tests

Use CMake 3.24+, a C++23 compiler and standard library, libusb development files, and (for Python) a Python interpreter with development headers and pybind11 3.x. Place Astrial, Wirelink, and the host WLC compiler alongside this checkout:

```text
parent/
  wispcan-sdk/
  astrial/
  wirelink/
  wlc/target/release/wlc
```

Installed Astrial (USB component) and Wirelink (cpp_usb_ctrl component) packages work in place of the source checkouts. Point CMAKE_PREFIX_PATH at their installation prefixes. WLC must match the Wirelink major version; specify its path with -DWIRELINK_WLC_EXECUTABLE=... if needed. Only the wisp_host node is generated.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
PYTHONPATH=build/python python3 -c "import wispcan; print(wispcan.CanFrame(1, b'hello').data)"
```

Disable optional targets with WISPCAN_BUILD_PYTHON, WISPCAN_BUILD_TESTS, or WISPCAN_BUILD_EXAMPLES. WISPCAN_ENABLE_SOCKETCAN defaults on for Linux only. For a multi-configuration generator, build and test with `--config Release` and `-C Release`, respectively. Tests use in-memory frames and backends; importing the extension does not scan USB.

## Hardware Setup (Linux udev / Windows WinUSB)

**Linux:** For direct USB access from a local login, save these rules in `/etc/udev/rules.d/70-wispcan.rules`:

```udev
# WispCAN gs_usb
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="2fe3", ATTR{idProduct}=="0002", TAG+="uaccess"
# WispNative
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="2fe3", ATTR{idProduct}=="0003", TAG+="uaccess"
```

Run `sudo udevadm control --reload-rules`, then reconnect the adapter. If the kernel already owns the gs_usb interface, use its SocketCAN link instead; udev permissions do not release the interface.

**Windows:** For direct USB access, use WinUSB on the WispCAN data interface (interface 0) and management interface (interface 1, when present). If a driver change is needed, select the individual WispCAN interfaces in Zadig, not the composite parent.

## Choose an adapter and run a cycle

```python
import wispcan as w

for adapter in w.enumerate(probe_aliases=True):
    print(adapter.id, adapter.kind, adapter.alias)

with w.WispDevice.open_by_alias("bench") as dev:
    dev.configure(w.BitrateConfig())  # stopped: 1 Mbit/s nominal, 5 Mbit/s data
    dev.start(w.CanMode.Fd | w.CanMode.Loopback)
    replies = dev.exchange([w.CanFrame(0x201, bytes(8))], expect_rx=1,
                           timeout_us=2000)
    if replies:
        print(hex(replies[0].id), replies[0].data)
```

**WispNative** offers hardware filters, exact TX tags and ACKs, prioritized RX, device-clock sync, watchdogs, scheduling and OTA. Its bulk stream and IF1 control client share one claimed USB handle. Discovery accepts both the firmware's FF/57/43 control descriptor and FF/57/58.

**gs_usb** uses the adapter's advertised timing limits. WispCAN gs_usb firmware also offers IF1 management (including alias, identify, clock sync and OTA); a generic gs_usb adapter does not. **SocketCAN** uses an existing Linux CAN link. Configure its bitrate, controller mode and link state through the OS before opening it; starting a socket does not reprogram the controller. A kernel-bound USB interface is not detached automatically.

Use `open(id)` for an exact selection. `open_first()` tries native, WispCAN gs_usb, other gs_usb, then SocketCAN. Alias probes are opt-in; a busy or inaccessible device still appears, without an alias. Missing or ambiguous aliases are errors.

### Timing, buffering and callbacks

* Zero sample points select 87.5% nominal for FD (75% for Classic) and 75% data. At 40 MHz and the default rates, this gives 40 nominal time quanta per bit with the sample at 35, and 8 data quanta with the sample at 6.
* `exchange` arms a receiver before writing. Only new RX arrivals count; TX echoes, errors and previously queued frames do not. Replies are consumed by the exchange, not duplicated in the normal queue. On timeout it returns the partial batch. This is a count, not a request-ID matcher: use hardware filters and check feedback IDs on a shared bus.
* Timeouts for receive and exchange are **microseconds**. A synchronous TX transfer has its own transport timeout; expiry of the RX deadline does not cancel an in-flight write. Queued receive calls return as soon as data is available.
* RX, TX ACK and bus-event callbacks run on a reader thread outside the RX queue lock. Keep them short: hand blocking I/O, stop/close, and ownership changes back to the application thread. Use a context manager in Python, particularly with callbacks. Callback failures are surfaced by the next data operation.
* `timestamp_us` is device time. `sync_clock()` samples the adapter against the host monotonic clock; its returned estimator reports slope in ppm and RMS residual in microseconds. With less than 0.5 s between the earliest and latest retained samples, the estimator fits offset only and reports 0 ppm. Frames then carry `host_timestamp_us`. On backends without a hardware clock the receive path records host arrival time. Sample at least once per half-wrap (about 35 minutes) to resolve 32-bit timer epochs.
* Change global filter policy while stopped. `update_filter_range` updates a slice of one table without clearing other rules. To flash, stop first, pass the **signed image bytes** to `ota_flash`, then explicitly reboot. After verifying the new firmware, call `ota_confirm` if using a test swap.

[Python quickstart](examples/py_quickstart.py) runs a 1 kHz WispNative loopback exchange. [C++ motor loop](examples/cpp_motor_loop_1khz.cpp) reports P50/P99 for complete cycles and counts incomplete rounds separately:

```sh
build/motor_loop --loopback --motors 8 --rounds 1000 --alias bench
```

Without loopback, the example uses a bench feedback protocol: requests at 0x200+i and eight-byte replies at 0x180+i. Adapt it to your controller before use. The period is a host scheduling target, not a real-time guarantee.

## Install or embed

```sh
cmake --install build --prefix "$PWD/build/prefix"
# Or build and install the Python package (same native dependencies):
python3 -m pip install .
```

Point your application's CMAKE_PREFIX_PATH at the prefix:

```cmake
find_package(wispcan CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE wispcan::wispcan)
```

C++ consumers include [device.hpp](include/wispcan/device.hpp); C consumers include [wispcan_c.h](include/wispcan/wispcan_c.h). In C, inspect the status before reading output parameters; `wisp_last_error()` returns a thread-local diagnostic. `wisp_close()` releases the opaque handle. For injected/offline C++ transports, construct WispDevice with a unique_ptr to an IBackend implementation.
