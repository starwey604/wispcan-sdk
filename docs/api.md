# API Overview

Guided map of the C++23 API, Python bindings, and C11 ABI. Consult the header files directly for exact function signatures and struct field types.

## Headers

- [`include/wispcan/device.hpp`](../include/wispcan/device.hpp) — `WispDevice` and `IBackend`.
- [`include/wispcan/types.hpp`](../include/wispcan/types.hpp) — frames, timing, modes, filters, diagnostics, scheduling, OTA structs, and `WispError`.
- [`include/wispcan/clock_sync.hpp`](../include/wispcan/clock_sync.hpp) — `TimestampUnwrapper` and `ClockEstimator`.
- [`include/wispcan/ota_image.hpp`](../include/wispcan/ota_image.hpp) — MCUboot header parser and `crc32_ieee`.
- [`include/wispcan/batch_codec.hpp`](../include/wispcan/batch_codec.hpp) — native batch encoder/decoder and `needs_zlp`.
- [`include/wispcan/wispcan_c.h`](../include/wispcan/wispcan_c.h) — C11 ABI (`WISP_ABI_VERSION == 1`).
- [`include/wispcan/native_proto.h`](../include/wispcan/native_proto.h) — wire constants and packed header layouts.

## C++ and Python Core Types

Python exposes the `wispcan` namespace directly (`import wispcan as w`) using the same class and enum names as `namespace wispcan`:

| C++ Type | Python Name | Purpose |
| --- | --- | --- |
| `WispDevice` | `WispDevice` | Device lifecycle, TX/RX, `exchange`, callbacks, filters, clock sync, scheduling, OTA. |
| `IBackend` | — | Abstract transport interface for offline C++ testing and custom backends. |
| `AdapterInfo`, `BackendKind` | `AdapterInfo`, `BackendKind` | Discovery metadata from `enumerate(probe_aliases=False)`. |
| `CanFrame` | `CanFrame` | CAN Classic / FD frame payload, flags, `tx_tag`, `timestamp_us`, `host_timestamp_us`. |
| `BitrateConfig`, `TdcMode` | `BitrateConfig`, `TdcMode` | Bitrate, sample points, FD toggle, and TDC settings. |
| `CanMode` | `CanMode` | Bitmask flags (`Fd`, `Loopback`, `ListenOnly`, `OneShot`, `TxFifoOrder`, `AutoRecover`, `ErrEvents`). |
| `SendBatchOptions`, `StreamConfig` | `SendBatchOptions`, `StreamConfig` | Batch flush hints, RX coalescing timers, and stream watchdog. |
| `FilterTable`, `FilterRule`, `GlobalFilterPolicy`, `FilterMode`, `FilterAction` | Same names | Hardware acceptance filter rules and default policies. |
| `TxAck`, `TxStatus`, `BusEvent`, `DeviceStats` | Same names | Reader callback payloads and host/device statistics. |
| `ClockSyncSample`, `ClockEstimator`, `TimestampUnwrapper` | Same names | Device-to-host clock synchronization and 32-bit timer unwrapping. |
| `SlotConfig`, `SlotStatus`, `SchedAction` | Same names | Device-side periodic TX scheduling. |
| `Capabilities`, `DeviceInfo`, `LinkDiag` | Same names | Firmware version, hardware limits, UID/alias, and CAN error counters. |
| `OtaInfo`, `ImageVersion`, `OtaProgress` | `OtaInfo`, `ImageVersion` | Firmware slot status and OTA update metadata (`OtaProgress` is C++ only). |
| `WispError` | `WispError` | Runtime error exception (C++ includes `int status`). |

`enumerate()` is available both as `WispDevice::enumerate()` and, in Python, as the module-level function `wispcan.enumerate()`.

Python notes: `CanFrame` omits the C++-only `error` and `source` fields (`FrameSource` is not bound). `WispDevice.ota_flash()` omits the C++ progress callback, and `ota_image.hpp` helpers and `compute_timing()` are C++ only.

## C11 ABI Function Groups

All fallible C functions return `0` on success or `-1` on error and set `wisp_last_error()` on the calling thread.

| Group | Functions |
| --- | --- |
| Discovery and Lifecycle | `wisp_enumerate`, `wisp_open`, `wisp_open_first`, `wisp_open_by_alias`, `wisp_close` |
| Defaults and CAN State | `wisp_default_bitrate_config`, `wisp_default_stream_config`, `wisp_configure`, `wisp_start`, `wisp_stop` |
| Frame Transfer | `wisp_send`, `wisp_send_batch`, `wisp_receive`, `wisp_exchange` |
| Stream and Filters | `wisp_set_stream_config`, `wisp_set_filters`, `wisp_get_filters` |
| Clock and Device Control | `wisp_get_clock_sync`, `wisp_sync_clock`, `wisp_identify`, `wisp_set_alias` |
| Diagnostics | `wisp_last_error` |

Callbacks, `update_filter_range`, periodic TX slots, OTA, `capabilities`, `device_info`, `link_diag`, `stats`, `recover`, `abort_tx`, `reset_stats`, `echo`, and `reboot` are C++ and Python only.
