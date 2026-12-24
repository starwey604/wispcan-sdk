import unittest
import wispcan as w

class SDK(unittest.TestCase):
    def test_buffers(self):
        f = w.CanFrame(0x123, bytearray(range(8)), tx_tag=0x4321)
        self.assertEqual(f.data, bytes(range(8)))
        f.data = memoryview(b'abcdef')[::2]
        self.assertEqual(f.data, b'ace')
        wire, = w.encode_tx_batches([f])
        self.assertEqual(wire[8:], bytes.fromhex("23010000 21430303 61636500"))
        with self.assertRaises(ValueError):
            f.data = b'x'*65
        with self.assertRaises(ValueError):
            w.CanFrame(2048)
    def test_fd_and_clock(self):
        self.assertTrue(w.BitrateConfig().fd)
        self.assertEqual(w.StreamConfig().fifo1_flush_us, 1000)
        clock = w.ClockEstimator()
        clock.add_sample(10, 1010)
        clock.add_sample(20, 1020)
        self.assertEqual(clock.device_to_host_us(500), 1500)
        frame = w.CanFrame(1, b'123')
        raw, = w.encode_tx_batches([frame])
        batch = w.decode_rx_batch(raw, w.TimestampUnwrapper(), clock)
        self.assertEqual(batch.frames[0].data, b'123')
        self.assertEqual(batch.frames[0].host_timestamp_us, 1000)
        with self.assertRaises(ValueError):
            w.decode_rx_batch(raw[:-1], w.TimestampUnwrapper())
    def test_management(self):
        p = w.GlobalFilterPolicy.from_gfc_flags(0x26)
        self.assertEqual(p.standard,w.FilterAction.Reject)
        self.assertEqual(p.to_gfc_flags(),0x26)
        self.assertEqual(int(w.CanMode.Fd | w.CanMode.Loopback),3)

if __name__ == '__main__':
    unittest.main()
