# Troubleshooting

Diagnose common `wispcan-sdk` errors by matching the reported `WispError` message or `wisp_last_error()` string.

## Device Busy or Kernel Owns Interface

**Symptoms:** `Cannot claim usb://...`, `WL_ERR_BUSY`, or `WISP_BUSY`.

- **Linux `gs_usb` kernel module:** `wispcan-sdk` disables automatic kernel driver detach. If the kernel `gs_usb` module owns interface 0, either open the SocketCAN interface (`socketcan://can0`) or unbind the USB interface from `gs_usb` before opening it directly over USB.
- **Another process holds the handle:** Close other tools (such as Canopy, `candump`, or another Python process) using the same adapter.
- **Duplicate USB selector:** If two adapters share identical VID, PID, empty serial number, and empty port path, the SDK refuses to guess and fails to open.

## Linux Permission Denied

**Symptoms:** `Cannot claim usb://...` or `enumerate(probe_aliases=True)` lists the adapter with an empty `alias`.

Install the udev rules in [Platform Setup](platform-setup.md), run `sudo udevadm control --reload-rules`, and reconnect the adapter. Udev rules only grant access; they do not detach an active kernel driver.

## Windows Driver Misconfiguration

**Symptoms:** `Cannot claim usb://...`, missing adapter in `enumerate()`, or `No Wisp control interface` on a WispCAN adapter.

Open Zadig and verify that **WinUSB** is installed on **interface 0** and (when present) **interface 1** individually, not on the USB composite parent device. See [Platform Setup](platform-setup.md).

## Alias Missing or Ambiguous

**Symptoms:** `Alias is empty`, `Alias not found: <alias>`, or `Ambiguous alias`.

- Verify the alias with `enumerate(probe_aliases=True)`. If another process already claims interface 1, the adapter still appears in `enumerate()`, but its `alias` is blank and `open_by_alias()` cannot match it.
- Aliases are stored on WispCAN adapters via `set_alias()` (maximum 32 bytes, no NUL bytes). Generic `gs_usb` and SocketCAN interfaces are not probed for aliases.
- If two connected adapters share the same alias, `open_by_alias()` throws `Ambiguous alias`. Open one by exact `id` from `enumerate()` and rename it with `set_alias()`.

## Backend and Lifecycle Errors

| Error Message | Cause and Fix |
| --- | --- |
| `No CAN adapters found` | No recognized USB adapter or Linux `can*`/`vcan*` interface exists. Check USB cabling, drivers, or `WISPCAN_ENABLE_SOCKETCAN`. |
| `No Wisp control interface` | Called an IF1 management method (`sync_clock`, `set_filters`, `identify`, `ota_flash`, etc.) on generic `gs_usb` or SocketCAN. |
| `Mode requires WispNative` | Passed `OneShot`, `TxFifoOrder`, `AutoRecover`, or `ErrEvents` to a `gs_usb` or SocketCAN backend. |
| `Configure a stopped device` | Called `configure()` after `start()`. Call `stop()` first. |
| `FD mode must agree with configured timing` | `BitrateConfig::fd` does not match `CanMode::Fd` passed to `start(CanMode)`. |
| `Cannot bind socketcan://...` | Interface does not exist, lacks FD support when `CanMode::Fd` is set, or lacks permissions. Bring the link up with `ip link`. |
| `Stop CAN before flashing` | Called `ota_flash()` while the channel is running. Call `stop()` first. |
| `Cannot stop on reader thread` / `Device busy during reader callback` | Called `stop()`, `close()`, or another lifecycle method from inside an RX, TX ACK, or bus-event callback. Move it to an application thread. |

## Timeouts and Incomplete Exchanges

- `receive()` returning `None` / `std::nullopt` or `exchange()` returning fewer than `expect_rx` frames is not an error; the microsecond deadline expired.
- Check bitrate match, bus termination (120 Ω at both ends), hardware filters (if `GlobalFilterPolicy` is `Reject`, ensure reply IDs are allowed), and whether the channel was started in `ListenOnly` mode.
- `Native bulk write failed`, `gs_usb TX failed`, or `SocketCAN TX failed` indicates the 50 ms synchronous TX transfer timed out or the link disconnected (check bus ACK on a single-node bus without `CanMode::Loopback`).
- `Invalid or interrupted native transfer` or `CAN reader disconnected` surfaces on the next data call after a USB unplug or reader thread failure.

## `WispError` Status Codes

In C++, `WispError::status` distinguishes the error layer:

- `-1`: local SDK validation or transport error (message text describes the cause).
- Positive (`1`..`13`): firmware `WispStatus` rejection (`WISP_BAD_PARAM`, `WISP_BAD_STATE`, `WISP_CAN_ACTIVE`, `WISP_CRC_MISMATCH`, `WISP_BUSY`, `WISP_NOT_SUPPORTED`, etc.).
- Other negative values: Wirelink transport or session error (formatted via `wl_err_str`).
