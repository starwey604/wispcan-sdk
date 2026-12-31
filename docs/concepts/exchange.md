# Batch Exchange

Send a burst of CAN frames and collect the expected replies in one synchronized call with `exchange()`.

## Semantics

`exchange(tx_frames, expect_rx, timeout_us)` is designed for deterministic request/response control cycles:

1. **Serialized exchanges:** Concurrent calls to `exchange()` on the same `WispDevice` are serialized by an internal exchange lock.
2. **Arm before write:** Before transmitting `tx_frames`, the SDK arms the reader thread to capture up to `expect_rx` incoming frames until `now + timeout_us`.
3. **Device flush hint:** On WispNative, the final outgoing 512-byte batch carries `expect_rx` and `expect_timeout_us` in its header so the adapter flushes the IN transfer immediately once `expect_rx` replies arrive.
4. **Counting rule:** Only newly arriving RX data frames (`FrameSource::Rx`) count toward `expect_rx`. TX echoes/ACKs, bus error frames, and frames already sitting in the normal RX queue before `exchange()` do not count.
5. **No queue duplication:** Captured replies are placed directly into the `exchange()` return vector and are not inserted into the normal `receive()` / `receive_batch()` queue. If an RX callback is registered, it still sees every received frame.
6. **Partial return on timeout:** When `timeout_us` expires before `expect_rx` frames arrive, `exchange()` returns whatever frames were collected so far (possibly empty) instead of throwing.
7. **Count, not ID matching:** `exchange()` counts incoming RX frames regardless of CAN ID. On a shared bus, unrelated traffic counts toward `expect_rx`.

> [!IMPORTANT]
> Because `exchange()` counts frames rather than matching request IDs, install hardware filters (see [Hardware Filters](filters.md)) to reject unrelated IDs and verify reply IDs and lengths in your application loop.

## Limits

- `tx_frames` must be non-empty.
- `expect_rx` must be between `0` and `63` (matching `WISP_BATCH_MAX_FRAMES`). Passing `expect_rx > 63` or an empty `tx_frames` span throws `WispError("Invalid exchange")`.
- On timeout, the RX deadline expires on the host, but it does not cancel an in-flight synchronous USB OUT write. See [Bit Timing and Timeouts](timing.md).

## Examples

### Python

```python
import wispcan as w

requests = [w.CanFrame(0x200 + i, bytes(8)) for i in range(4)]
replies = dev.exchange(requests, expect_rx=4, timeout_us=2000)

by_id = {f.id: f for f in replies if 0x180 <= f.id < 0x184 and f.len == 8}
if len(by_id) < 4:
    print(f"Incomplete cycle: got {len(by_id)}/4 valid replies")
```

### C++

```cpp
std::vector<wispcan::CanFrame> requests(4);
for (uint32_t i = 0; i < 4; ++i)
  requests[i] = {.id = 0x200 + i, .len = 8, .fd = true, .brs = true};

auto replies = dev->exchange(requests, /*expect_rx=*/4, /*timeout_us=*/2000);
for (const auto &f : replies) {
  if (f.id >= 0x180 && f.id < 0x184 && f.len == 8) {
    // Process verified feedback frame.
  }
}
```

## When to Use `send_batch()` Instead

Use `send_batch(frames, SendBatchOptions{expect_rx, expect_timeout_us, flush_hint})` if you want WispNative batch packing and device flush hints while consuming replies asynchronously through `receive_batch()` or `set_rx_callback()`.
