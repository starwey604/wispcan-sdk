# Threading and Callbacks

Understand the `WispDevice` reader thread, callback restrictions, lifecycle locking, and how reader failures surface to application code.

## Reader Thread Model

When `start()` succeeds, `WispDevice` spawns one background reader thread (`std::jthread`) that polls `IBackend::read()` in 10 ms slices until `stop()` or `close()` joins it.

For each decoded batch, the reader thread:

1. Locks the internal queue mutex to update `DeviceStats`, unwrap timestamps, route replies to an active `exchange()`, or append frames to the host RX queue (8192-frame capacity; oldest frame is dropped on overflow and increments `stats.rx_overflows`).
2. Copies the registered callback functors (`rx`, `tx_ack`, `bus_event`) and releases the queue mutex.
3. Notifies waiters (`receive`, `receive_batch`, `exchange`).
4. Invokes the callbacks **outside** the RX queue lock in order: RX frames, TX ACKs, then bus events.

Register or clear callbacks at any time using `set_rx_callback()`, `set_tx_ack_callback()`, and `set_bus_event_callback()`. Passing an empty callable (`nullptr` in C++, `None` in Python) removes the callback.

## Rules for Callbacks

Keep callbacks short and non-blocking:

- Do not call `stop()` or `close()` from a reader callback. Calling `stop()` on the reader thread throws `WispError("Cannot stop on reader thread")` (or `"Device busy during reader callback"` if a lifecycle transition is already active).
- Do not perform blocking I/O, slow logging, or heavy computation inside a callback; it stalls USB bulk IN draining and increases the chance of USB queue overflows (the USB read queue holds 4096 packets).
- Hand off frames to an application queue or lock-free ring buffer and perform `exchange()`, `stop()`, `close()`, or management RPCs from an application thread.

> [!NOTE]
> C++ and Python `WispDevice` release the GIL around blocking C++ operations in Python, and re-acquire the GIL when invoking Python callbacks on the reader thread.

## Python Context Manager

Always manage `WispDevice` with a `with` statement in Python, especially when callbacks are registered:

```python
import queue
import wispcan as w

inbox: queue.Queue[w.CanFrame] = queue.Queue()

with w.WispDevice.open_first() as dev:
    dev.configure()
    dev.set_rx_callback(inbox.put_nowait)
    dev.start(w.CanMode.Fd | w.CanMode.Loopback)
    dev.send(w.CanFrame(0x201, bytes(8)))
    frame = inbox.get(timeout=0.1)
    print(hex(frame.id), frame.data)
```

Exiting the `with` block calls `dev.close()`, which stops and joins the reader thread cleanly before Python object teardown or interpreter shutdown.

## Concurrency and Error Surfacing

- `send()`, `send_batch()`, and `exchange()` serialize outgoing transfers on a TX mutex while holding a shared lifecycle lock, so control RPCs (such as `link_diag()`) can run concurrently with TX without blocking `stop()` behind a long `exchange()` timeout.
- `configure()`, `start()`, `stop()`, `close()`, `set_stream_config()`, `ota_flash()`, and `reboot()` take an exclusive lifecycle lock.
- If the reader thread catches an exception (for example, USB disconnect, invalid native transfer, or an exception raised inside a user callback), the reader thread stops and stores that exception. The stored exception is rethrown on the next data call (`send`, `send_batch`, `exchange`, `receive`, or `receive_batch`). Calling `start()` again clears the stored failure.
