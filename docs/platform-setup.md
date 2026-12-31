# Platform Setup

Configure OS permissions and drivers so `wispcan-sdk` can claim USB adapters or open Linux SocketCAN links.

## Recognized USB Identifiers

This table lists the USB vendor and product IDs recognized by `wispcan-sdk`.

| Adapter Type | VID | PID | Interfaces |
| --- | --- | --- | --- |
| WispCAN gs_usb | `0x2fe3` | `0x0002` | Interface 0 (gs_usb bulk), Interface 1 (Wisp control, optional) |
| WispNative | `0x2fe3` | `0x0003` | Interface 0 (`FF/57/4E` bulk `0x81`/`0x02`), Interface 1 (Wisp control) |
| Generic gs_usb | `0x1d50` | `0x606f` | Interface 0 (gs_usb bulk) |
| Generic gs_usb | `0x1209` | `0x2323` | Interface 0 (gs_usb bulk) |
| Generic gs_usb | `0x1209` | `0xca01` | Interface 0 (gs_usb bulk) |

On WispCAN adapters, interface 1 uses vendor class `0xFF`, subclass `0x57`, and protocol `0x43` or `0x58`.

## Linux Direct USB Access

To access WispCAN adapters directly over USB from a local user session without root, create `/etc/udev/rules.d/70-wispcan.rules`:

```udev
# WispCAN gs_usb
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="2fe3", ATTR{idProduct}=="0002", TAG+="uaccess"
# WispNative
SUBSYSTEM=="usb", ENV{DEVTYPE}=="usb_device", ATTR{idVendor}=="2fe3", ATTR{idProduct}=="0003", TAG+="uaccess"
```

Add matching rules for generic gs_usb VID/PID pairs from the table above if you open them directly over USB.

Reload the rules and reconnect the adapter:

```sh
sudo udevadm control --reload-rules
sudo udevadm trigger
```

Unplug and replug the USB cable so the updated permissions apply to the device node.

> [!NOTE]
> `wispcan-sdk` opens USB handles with kernel driver auto-detach disabled. If the Linux `gs_usb` kernel module already owns interface 0, udev permissions do not release it. Either use the SocketCAN link (`socketcan://can0`) or unbind the kernel driver manually.

## Linux SocketCAN

SocketCAN uses an existing `can*` or `vcan*` network interface exposed under `/sys/class/net`. Configure bitrate, FD mode, and link state through `ip` before opening the link in `wispcan-sdk`:

```sh
sudo ip link set can0 type can bitrate 1000000 dbitrate 5000000 fd on
sudo ip link set can0 up
```

Calling `configure()` or `start()` on a SocketCAN device does not reprogram the kernel CAN controller or bring the interface up.

## Windows WinUSB Setup

Direct USB access on Windows requires the `WinUSB` driver on each claimed interface:

1. Connect the adapter and open [Zadig](https://zadig.akeo.ie/).
2. Enable **Options -> List All Devices**.
3. Uncheck **Options -> Ignore Hubs or Composite Parents** only to verify structure, then do not select the composite parent.
4. Select **WispCAN interface 0** (the data interface) and install **WinUSB**.
5. When interface 1 (the Wisp management interface) is present, select **interface 1** separately and install **WinUSB**.

> [!IMPORTANT]
> Install WinUSB on the individual interfaces (interface 0 and, when present, interface 1), not on the USB composite parent device. Binding WinUSB to the composite parent prevents libusb from claiming interface 1 alongside interface 0.

Reconnect the adapter after driver installation if enumeration does not immediately show both endpoints and `has_wisp_ext`.
