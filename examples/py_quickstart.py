"""WispNative bench loopback: one 1M/5M FD exchange every millisecond."""
import time
import wispcan as w

def main():
    for adapter in w.enumerate(probe_aliases=True):
        print(adapter.id, adapter.alias)
    with w.WispDevice.open_first() as dev:
        dev.configure(w.BitrateConfig())
        table = w.FilterTable()
        rule = w.FilterRule()
        rule.id1, rule.id2 = 0x200, 0x207
        table.standard = [rule]
        policy = w.GlobalFilterPolicy()
        policy.standard = policy.extended = w.FilterAction.Reject
        table.policy = policy
        dev.set_filters(table)
        clock = dev.sync_clock()
        print(f"Clock fit: {clock.rms_error_us():.1f} µs RMS")
        dev.start(w.CanMode.Fd | w.CanMode.Loopback)
        frames = [w.CanFrame(0x200+i, bytes(8)) for i in range(8)]
        dev.send(frames[0])
        first = dev.receive(timeout_us=20_000)
        if first is None:
            raise TimeoutError("No loopback frame")
        tick = time.monotonic_ns()
        complete = 0
        for _ in range(1000):
            complete += len(dev.exchange(frames, expect_rx=8, timeout_us=2000)) == 8
            tick = max(tick + 1_000_000, time.monotonic_ns())
            time.sleep(max(0, (tick-time.monotonic_ns())/1e9))
        print(f"{complete}/1000 complete exchanges")

if __name__ == "__main__":
    main()
