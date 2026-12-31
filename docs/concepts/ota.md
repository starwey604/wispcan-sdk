# Firmware OTA Updates

Flash signed MCUboot firmware `.bin` images to a WispCAN adapter, reboot into the new image, and confirm test swaps.

## Prerequisites

- A WispCAN adapter with an IF1 management interface (WispNative or WispCAN `gs_usb`).
- A signed firmware `.bin` file compatible with the adapter's MCUboot slot size (`ota_info().max_image_bytes`).
- C++ or Python (`wispcan_c.h` does not expose OTA functions).

## Flashing Procedure

1. Stop the CAN channel first. Calling `ota_flash()` while the device is running throws `WispError("Stop CAN before flashing")`.
2. Inspect `ota_info()` if you want to check current slot versions (`slot0_ver`, `slot1_ver`), confirmation state (`img_confirmed`), and `max_image_bytes`.
3. Pass the complete signed `.bin` image bytes to `ota_flash(image, permanent=False)`.
4. Call `reboot()` explicitly to detach USB and cold-reset into the new firmware. `ota_flash()` does not reboot the adapter automatically.
5. After reconnecting and verifying that the new firmware operates as expected, call `ota_confirm()` if you flashed with `permanent=False` (test swap). Without confirmation, MCUboot reverts to the previous image on the next reset.

### Python Example

```python
from pathlib import Path
import wispcan as w

image = Path("wispcan_firmware_signed.bin").read_bytes()

with w.WispDevice.open_by_alias("bench") as dev:
    info = dev.ota_info()
    print(f"Slot 0: {info.slot0_ver.major}.{info.slot0_ver.minor}.{info.slot0_ver.revision}")
    print(f"Max image size: {info.max_image_bytes} bytes")

    dev.stop()
    dev.ota_flash(image, permanent=False)
    dev.reboot()

# Reconnect after USB re-enumeration, verify behavior, then confirm:
with w.WispDevice.open_by_alias("bench") as dev:
    dev.ota_confirm()
```

### C++ Progress Callback

In C++, `WispDevice::ota_flash()` accepts an optional `std::function<void(OtaProgress)>` callback (`OtaProgress{bytes_written, total_bytes}`):

```cpp
dev->stop();
dev->ota_flash(image_bytes, /*permanent=*/false, [](wispcan::OtaProgress p) {
  std::cout << p.bytes_written << "/" << p.total_bytes << " bytes\n";
});
dev->reboot();
```

`ota_flash()` writes chunks of at most `min(ota_info().max_chunk_bytes, 192)` bytes. If any write or verification step fails, the SDK automatically sends `ota_abort` before rethrowing `WispError`.

> [!NOTE]
> The C++ progress callback runs synchronously while `ota_flash()` holds the exclusive lifecycle lock. It may call read-only queries on the device (such as `device_info()`), but calling lifecycle methods (`start`, `stop`, `close`, `reboot`) throws `WispError("Cannot change lifecycle from OTA progress callback")`.

The Python binding `WispDevice.ota_flash(image, permanent=False)` does not expose the progress callback.

## C++ Image Validation Helpers

Include `<wispcan/ota_image.hpp>` to inspect a signed `.bin` file before connecting to an adapter:

- `parse_mcuboot_image(bytes)` / `parse_mcuboot_header(first_chunk, total_bytes)` — verifies the MCUboot magic (`0x96f3b83d`), header and body bounds, and `max_image_size` (88 KiB), returning `std::optional<ImageHeader>` (`hdr_size`, `img_size`, `ih_ver`).
- `crc32_ieee(bytes)` — computes the IEEE CRC-32 passed to `ota_begin`.

`ota_flash()` runs `parse_mcuboot_image()` automatically and throws `WispError("Invalid MCUboot image or slot size")` if validation fails.
