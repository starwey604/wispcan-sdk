# Python Quickstart

Enumerate adapters, open a device, configure CAN FD timing, transfer frames, and handle errors in Python.

## Prerequisites

Install the `wispcan` Python extension ([Installation](installation.md)) and configure USB or SocketCAN permissions ([Platform Setup](platform-setup.md)).

## Enumerate and Open an Adapter

Call `enumerate()` to discover USB and SocketCAN adapters. Pass `probe_aliases=True` to query stored aliases from WispCAN adapters over their management interface.

```python
import wispcan as w

for adapter in w.enumerate(probe_aliases=True):
    print(adapter.id, adapter.kind, adapter.alias, adapter.supports_fd)
```

Three factory methods open a `WispDevice`:

- `w.WispDevice.open(adapter_id)` — open one exact adapter ID (such as `"usb://..."` or `"socketcan://can0"`).
- `w.WispDevice.open_by_alias("bench")` — probe aliases and open the single matching WispCAN adapter.
- `w.WispDevice.open_first(prefer_native=True)` — open the highest-priority available adapter (see [Backends](backends.md)).

## Configure, Start, Send, Receive, and Exchange

Use `WispDevice` as a context manager so `close()` always runs on exit, stopping the reader thread and releasing USB handles.

```python
import wispcan as w

with w.WispDevice.open_first() as dev:
    # Default BitrateConfig: 1 Mbit/s nominal, 5 Mbit/s data, FD enabled.
    cfg = w.BitrateConfig()
    dev.configure(cfg)

    # Start in CAN FD loopback mode for a single-adapter bench test.
    dev.start(w.CanMode.Fd | w.CanMode.Loopback)

    # Send a single CAN FD frame with BRS enabled (defaults: fd=True, brs=True).
    frame = w.CanFrame(0x201, bytes([1, 2, 3, 4, 5, 6, 7, 8]))
    dev.send(frame)

    # Receive one queued frame with a 2000 us timeout.
    rx = dev.receive(timeout_us=2000)
    if rx is not None:
        print(f"RX 0x{rx.id:x}: {rx.data.hex()}")

    # Run a synchronized batch exchange: send 2 frames, wait for 2 replies.
    batch = [
        w.CanFrame(0x201, bytes(8)),
        w.CanFrame(0x202, bytes(8)),
    ]
    replies = dev.exchange(batch, expect_rx=2, timeout_us=2000)
    for rep in replies:
        print(f"Reply 0x{rep.id:x} ({rep.len} bytes) at {rep.timestamp_us} us")

    dev.stop()
```

For Classic CAN, disable FD and BRS in both `BitrateConfig` and `CanFrame`:

```python
cfg = w.BitrateConfig()
cfg.fd = False
cfg.nominal_bitrate = 500_000
dev.configure(cfg)
dev.start(w.CanMode.Loopback)  # Do not set CanMode.Fd when cfg.fd is False
frame = w.CanFrame(0x100, b"\x01\x02", fd=False, brs=False)
```

`CanFrame.data` accepts any contiguous or strided single-byte buffer (`bytes`, `bytearray`, `memoryview`) up to 64 bytes for FD or 8 bytes for Classic CAN.

## Error Handling

Transport, protocol, lifecycle, and argument errors raise `w.WispError`. Invalid frame fields or buffer lengths raise Python `ValueError`.

```python
import wispcan as w

try:
    with w.WispDevice.open_by_alias("bench") as dev:
        dev.configure()
        dev.start(w.CanMode.Fd)
        replies = dev.exchange([w.CanFrame(0x201, bytes(8))], expect_rx=1, timeout_us=2000)
except w.WispError as exc:
    print(f"Adapter error: {exc}")
```

`receive()` returns `None` on timeout, `receive_batch()` returns a list (empty on timeout), and `exchange()` returns whatever replies arrived before `timeout_us` expired. Timeouts are not exceptions.
