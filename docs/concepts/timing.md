# Bit Timing and Timeouts

Configure CAN Classic and CAN FD bitrates, sample points, transceiver delay compensation (TDC), and understand receive vs. transport timeouts.

## Default Bitrate Configuration

`BitrateConfig` (and `wisp_default_bitrate_config()` in C) defaults to:

- `nominal_bitrate = 1000000` (1 Mbit/s)
- `data_bitrate = 5000000` (5 Mbit/s)
- `fd = true`
- `nominal_sample_point = 0.0` (auto)
- `data_sample_point = 0.0` (auto)
- `tdc_mode = TdcMode::Auto` (`tdco = 0`, `tdcf = 0`)

Call `configure()` while the device is stopped. When calling `start(CanMode)`, `CanMode::Fd` must agree with `BitrateConfig::fd`, otherwise `start()` throws `WispError("FD mode must agree with configured timing")`.

## Sample Point Defaults

Leaving `nominal_sample_point` or `data_sample_point` at `0.0` selects the SDK defaults during `configure()` / `start()`:

| Phase | Mode | Default Sample Point |
| --- | --- | --- |
| Nominal | CAN FD (`fd = true`) | `0.875` (87.5%) |
| Nominal | Classic CAN (`fd = false`) | `0.75` (75%) |
| Data | CAN FD (`fd = true`) | `0.75` (75%) |

Custom sample points must lie in `(0.5, 0.95]`.

On WispNative, the SDK reads `capabilities().can_core_clk_hz` and computes `BitTiming` (`prop_seg`, `phase_seg1`, `phase_seg2`, `sjw`, `brp`) with `compute_timing()`. On `gs_usb`, the SDK queries the adapter's `BtConst` / `BtConstExt` clock and prescaler bounds and solves within those hardware limits. On SocketCAN, timing is configured through the OS before opening the link.

## 40 MHz Time Quanta Example

With a 40 MHz CAN core clock and the default 1 Mbit/s nominal and 5 Mbit/s data rates:

| Phase | Bitrate | BRP | Total TQ | `prop_seg` + `phase_seg1` | `phase_seg2` | `sjw` | Sample Point |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Nominal | 1 Mbit/s | 1 | 40 | 34 (`17 + 17`) | 5 | 5 | `35 / 40` (87.5%) |
| Data | 5 Mbit/s | 1 | 8 | 5 (`2 + 3`) | 2 | 2 | `6 / 8` (75.0%) |

Each bit consists of `1` sync quantum plus `prop_seg + phase_seg1 + phase_seg2` quanta, and `brp * total_tq * bitrate == clock_hz`. If no solution exists within hardware bounds and 5% bitrate tolerance, `compute_timing()` throws `WispError("Unachievable CAN timing")`.

## Receive Timeouts vs. Transport Timeouts

All application-facing receive and exchange deadlines are in **microseconds (µs)**:

- `receive(timeout_us)` and `receive_batch(max_frames, timeout_us)` default to `2000` µs (2 ms). If frames are already queued in the host RX ring, both return immediately without waiting for `timeout_us`.
- `exchange(tx_frames, expect_rx, timeout_us)` defaults to `2000` µs. The deadline is anchored right before arming and transmitting `tx_frames`.

Underlying transport I/O uses separate fixed timeouts in **milliseconds (ms)**:

- Synchronous TX transfers (`bulk_out` on WispNative and `gs_usb`, or socket write poll on SocketCAN) use a `50` ms transport timeout.
- Expiration of an `exchange()` microsecond deadline does not cancel an in-flight synchronous TX write; `exchange()` waits for the write to finish or fail, then evaluates the RX deadline.
- IF1 Wirelink control RPCs use a `3000` ms call timeout (`1000` ms per USB control transfer, `1500` ms connect timeout).

## Stream Coalescing Timers

On WispNative, `StreamConfig` controls adapter-side IN batching via `set_stream_config()`:

- `flush_us` (default `150` µs): maximum hold time for normal FIFO0 frames before flushing a partial batch.
- `fifo1_flush_us` (default `1000` µs): hold time for lower-priority FIFO1 frames.
- `max_batch_bytes` (default `512` bytes): maximum packed batch size (`16` to `512` bytes).
