# Periodic Scheduling and Watchdog

Configure device-side periodic CAN transmission slots and the stream host-activity watchdog on WispNative adapters.

## Prerequisites

- Periodic TX slots (`configure_slot`, `get_slot`, `control_slots`) require a WispCAN adapter with IF1 control and firmware scheduling support (`Capabilities::max_sched_slots > 0`). They are exposed in C++ and Python, not in the C11 ABI.
- The stream watchdog (`StreamConfig::watchdog_ms`) requires WispNative and is exposed in C++, Python, and C11 (`wisp_set_stream_config`).

## Periodic TX Slots

The adapter manages numbered transmit slots (`0` to `max_sched_slots - 1`; 8 slots on FD firmware). Each slot is defined by `SlotConfig`:

- `slot` (`uint8_t`): slot index.
- `frame` (`CanFrame`): CAN frame to transmit (validated with `valid_tx()`).
- `period_us` (`uint32_t`, default `1000` µs): transmission interval in µs (firmware range: `500` to `10,000,000` µs).
- `phase_us` (`uint32_t`, default `0` µs): phase offset relative to the schedule base.
- `enabled` (`bool`, default `true`): enables the slot configuration.
- `failsafe` (`bool`, default `false`): marks the slot as a failsafe frame.
- `oneshot` (`bool`, default `false`): transmits once instead of repeating.

Use three methods on `WispDevice` to manage slots:

- `configure_slot(cfg)`: upload one slot configuration.
- `get_slot(slot)`: read back `SlotStatus` (`cfg`, `tx_ok`, `tx_err`).
- `control_slots(action, mask)`: apply `SchedAction::Start`, `SchedAction::Stop`, or `SchedAction::Clear` to the slot bitmask (`1 << slot`).

Inspect active slots and counters through `link_diag()` (`sched_active_mask`, `sched_tx_ok`, `sched_tx_err`).

```python
import wispcan as w

with w.WispDevice.open_first() as dev:
    dev.configure()
    slot = w.SlotConfig()
    slot.slot = 0
    slot.frame = w.CanFrame(0x100, b"\x00" * 8)
    slot.period_us = 2000
    slot.phase_us = 0
    slot.enabled = True
    dev.configure_slot(slot)

    dev.start(w.CanMode.Fd)
    dev.control_slots(w.SchedAction.Start, mask=1 << 0)

    status = dev.get_slot(0)
    print(f"Slot 0 sent ok={status.tx_ok} err={status.tx_err}")

    dev.control_slots(w.SchedAction.Stop, mask=1 << 0)
```

## Stream Watchdog

Set `StreamConfig::watchdog_ms` to a non-zero timeout in ms with `set_stream_config()` to monitor host stream activity on WispNative (`0` disables the watchdog):

```python
cfg = w.StreamConfig()
cfg.watchdog_ms = 50
dev.set_stream_config(cfg)
```

When the watchdog triggers failsafe behavior, the adapter reports a `BusEvent` with bit `WISP_EVT_WATCHDOG_FAILSAFE` (`0x08`) set in `event_flags` via `set_bus_event_callback()`.

> [!CAUTION]
> Verify failsafe slot payloads and watchdog timeouts on a disconnected bench or loopback setup before enabling live motor actuators. An incorrect failsafe frame can command unintended motion when the host stops transmitting.
