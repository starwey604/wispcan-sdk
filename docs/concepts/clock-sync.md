# Clock Synchronization

Map 32-bit adapter timestamps (`timestamp_us`) onto the host monotonic clock (`host_timestamp_us`) using `sync_clock()` and `ClockEstimator`.

## Prerequisites

Device clock synchronization requires a WispCAN adapter with an IF1 management interface (WispNative or WispCAN `gs_usb`). Generic `gs_usb` and SocketCAN handles throw `WispError("No Wisp control interface")`.

## Device Time vs. Host Time

Every `CanFrame` carries two timestamps:

- `timestamp_us`: 64-bit unwrapped device time in µs, derived from the adapter's 32-bit hardware timer (`TimestampUnwrapper`).
- `host_timestamp_us`: host `steady_clock` timestamp in µs (`int64_t`), populated automatically once `ClockEstimator::has_lock()` is true.

On backends without hardware timestamps (SocketCAN, or `gs_usb` adapters without `HwTimestamp`), the receive path records host arrival time in `host_timestamp_us` directly and leaves `timestamp_us` at `0`.

## Running `sync_clock()`

`sync_clock(samples=8)` performs `samples` IF1 `get_clock_sync` RPCs spaced 2 ms apart:

1. For each sample, it brackets the RPC with the host monotonic clock and records the midpoint `before + rtt_us / 2` alongside the unwrapped device `now_tim9_us`.
2. When `samples >= 4`, it keeps the faster half (`samples / 2`) with the lowest USB round-trip time to reject scheduling spikes, sorts them in device-time order, and inserts them into a rolling 32-sample `ClockEstimator`.
3. It returns a copy of the updated `ClockEstimator`.

```python
import time
import wispcan as w

with w.WispDevice.open_first() as dev:
    est = dev.sync_clock(samples=8)
    print(f"locked={est.has_lock()} slope={est.slope_ppm():.1f} ppm rms={est.rms_error_us():.1f} us")
    time.sleep(0.6)
    est = dev.sync_clock(samples=8)
    print(f"after 0.6 s: slope={est.slope_ppm():.1f} ppm rms={est.rms_error_us():.1f} us")
```

In C, `wisp_sync_clock(dev, samples, &slope_ppm, &rms_error_us)` runs `sync_clock()` and requires `has_lock()` to be true (use `samples >= 2` on a fresh handle).

## Offset-Only and Drift Fitting

`ClockEstimator` retains up to 32 samples and computes the span `max_x - min_x` across retained device timestamps:

- **Span `< 500,000` µs (0.5 s):** USB jitter dominates crystal drift over short intervals. The estimator fixes slope to `1.0` (`slope_ppm() == 0.0`) and fits only the mean host-minus-device offset through the centroid.
- **Span `>= 500,000` µs (0.5 s):** The estimator runs ordinary least-squares linear regression and reports crystal skew via `slope_ppm()` and residual fit error via `rms_error_us()`.

Because one `sync_clock(8)` call spans roughly 14 ms, a single call at startup always fits offset-only (`0.0` ppm). Call `sync_clock()` again after at least 0.5 s if you want drift estimation.

`ClockEstimator` also exposes `device_to_host_us(device_us)` and `host_to_device_us(host_us)` for explicit conversions once `has_lock()` is true. Both throw if the estimator has fewer than two distinct samples.

## 32-Bit Timer Wrap and Resampling

The adapter hardware timer is 32-bit microsecond time, which wraps every `2^32` µs (about 71.58 minutes). `TimestampUnwrapper` resolves epochs using forward modular distance `< 0x80000000` µs (half-wrap, about **35.8 minutes**).

To prevent missed wraps on a quiet bus, call `sync_clock()` (or receive traffic) at least once every 35 minutes. Periodic `sync_clock()` calls also track thermal crystal drift over long sessions.
