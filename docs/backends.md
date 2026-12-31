# Backends

Compare the four adapter paths supported by `wispcan-sdk`, how `open_first()` ranks them, and how alias probing behaves.

For recognized USB VID/PID values and driver setup, see [Platform Setup](platform-setup.md).

## Capability Comparison

| Feature | WispNative | WispCAN gs_usb | Generic gs_usb | SocketCAN |
| --- | --- | --- | --- | --- |
| Bulk TX/RX batching (512 bytes) | Yes | No | No | No |
| Device `expect_rx` flush hint | Yes | No | No | No |
| Extra `CanMode` flags (`OneShot`, `TxFifoOrder`, `AutoRecover`, `ErrEvents`) | Yes | No | No | No |
| Hardware filters (`set_filters`, `update_filter_range`) | Yes | No | No | No |
| Exact TX tags and failure `TxStatus` ACKs | Yes | Echo `Ok` only | Echo `Ok` only | Echo `Ok` only, tag `0` |
| Prioritized RX (`fifo1`, `fifo1_flush_us`) | Yes | No | No | No |
| Device clock sync (`sync_clock`) | Yes | Yes (IF1) | No | No |
| Frame hardware timestamps | Yes | If adapter supports it | If adapter supports it | No (host arrival) |
| Stream watchdog (`watchdog_ms`) | Yes | No | No | No |
| Periodic TX scheduling (`configure_slot`, `control_slots`) | Yes | Firmware-dependent (IF1) | No | No |
| Firmware OTA (`ota_flash`, `ota_confirm`, `reboot`) | Yes | Yes (IF1) | No | No |
| Alias and LED identify (`set_alias`, `identify`) | Yes | Yes (IF1) | No | No |
| Bit timing source | SDK `compute_timing` + device `can_core_clk_hz` | Adapter `BtConst` / `BtConstExt` limits | Adapter `BtConst` / `BtConstExt` limits | Preconfigured via OS (`ip link`) |

## Backend Details

**WispNative** uses interface 0 for packed 512-byte bulk transfers and interface 1 (IF1) for Wirelink control RPCs over one shared claimed USB handle. Discovery accepts IF1 descriptors with vendor class `0xFF`, subclass `0x57`, and protocol `0x43` or `0x58`.

**WispCAN gs_usb** runs the `gs_usb` data protocol on interface 0 and exposes IF1 management (alias, identify, clock sync, diagnostics, and OTA) on interface 1. Bit timing follows the limits advertised by the adapter.

**Generic gs_usb** adapters run only interface 0 (`has_wisp_ext` is false). Calling any IF1 management method (`sync_clock`, `set_filters`, `identify`, `ota_flash`, and similar) throws `WispError("No Wisp control interface")`.

**SocketCAN** binds to an existing Linux `can*` or `vcan*` interface (`socketcan://<name>`). Configure bitrate, FD mode, and link state through the OS before opening it; `configure()` and `start()` do not reprogram the controller or bring the interface up. Calling IF1 methods on a SocketCAN handle throws `WispError("No Wisp control interface")`.

> [!NOTE]
> `wispcan-sdk` never detaches a kernel USB driver automatically. If Linux binds `gs_usb` to interface 0, open the corresponding `socketcan://can*` link or unbind the kernel driver manually.

## Selection Order in `open_first()`

`WispDevice::open_first(prefer_native)` sorts discovered adapters by rank and opens the first candidate that succeeds:

| Priority | `prefer_native = true` (default) | `prefer_native = false` |
| --- | --- | --- |
| 1 | WispNative | WispCAN gs_usb |
| 2 | WispCAN gs_usb | Generic gs_usb |
| 3 | Generic gs_usb | WispNative |
| 4 | SocketCAN | SocketCAN |

If an adapter fails to open (for example, it is already claimed), `open_first()` tries the next ranked candidate. If none can be opened, it throws the last open error, or `WispError("No CAN adapters found")` when the list is empty.

Use `open(id)` when you need one exact USB path or SocketCAN interface.

## Alias Probing Rules

- `enumerate(probe_aliases=false)` reads USB descriptors and `/sys/class/net` without claiming any interface; `AdapterInfo::alias` stays empty.
- `enumerate(probe_aliases=true)` opens IF1 briefly on WispCAN USB adapters to query `DeviceInfo::alias`.
- If a WispCAN adapter is busy or inaccessible during probing, the probe failure is ignored and the adapter still appears in the result with an empty `alias`.
- SocketCAN entries are never probed for aliases.
- `open_by_alias(alias)` runs `enumerate(true)` and requires one unique match. An empty alias, missing alias, or duplicate alias across two adapters throws `WispError`.
