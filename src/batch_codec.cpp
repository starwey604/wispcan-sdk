#include "wispcan/batch_codec.hpp"
#include "little_endian.h"
#include "tx_batches.hpp"
#include "wispcan/native_proto.h"
#include <algorithm>
namespace wispcan {
std::vector<EncodedBatch> encode_tx_batches(std::span<const CanFrame> fs,
                                            const SendBatchOptions &opt,
                                            size_t limit) {
  std::vector<EncodedBatch> batches;
  detail::visit_tx_batches(fs, opt, limit, [&](std::span<const uint8_t> chunk) {
    batches.push_back({{chunk.begin(), chunk.end()}});
  });
  return batches;
}
bool decode_rx_batch(std::span<const uint8_t> b, TimestampUnwrapper &u,
                     const ClockEstimator *clock, DecodedBatch &out) {
  if (b.size() < 8 || b.size() > 512 || b[0] != WISP_BATCH_MAGIC_VER || !b[1] ||
      b[1] > 63 || (b[2] & ~7))
    return false;
  auto next = u;
  DecodedBatch d;
  d.meta = {b[1], b[2], b[3], next.unwrap(le::u32(b.data() + 4))};
  size_t pos = 8;
  for (unsigned i = 0; i < b[1]; ++i) {
    if (pos + 8 > b.size())
      return false;
    auto p = b.data() + pos;
    auto id = le::u32(p);
    auto delta = le::u16(p + 4);
    auto ts = d.meta.base_ts_us + delta;
    uint8_t n = p[6], flags = p[7];
    bool rtr = id & WISP_ID_RTR, ack = flags & 24, err = id & WISP_ID_ERR;
    if (delta > 60000 || flags & ~63 || (ack && err) || ((ack || err) && rtr))
      return false;
    auto payload = p + 8;
    pos += 8 + (rtr ? 0 : ((n + 3) & ~3));
    if (pos > b.size())
      return false;
    if (ack) {
      if (n != 4 || (flags != 8 && flags != 16) || payload[2] > 5 ||
          payload[3] > 64 || ((flags == 8) != (payload[2] == 0)))
        return false;
      d.acks.push_back(
          {le::u16(payload), TxStatus(payload[2]), payload[3], ts});
    } else if (err) {
      if (n != 8 || flags)
        return false;
      d.events.push_back({payload[0], payload[1], payload[2], payload[3],
                          payload[4], payload[5], payload[6], payload[7], ts});
    } else {
      auto &f = d.frames.emplace_back();
      f.id = id & WISP_ID_MASK;
      f.extended = id & WISP_ID_IDE;
      f.rtr = rtr;
      f.fd = flags & 1;
      f.brs = flags & 2;
      f.esi = flags & 4;
      f.fifo1 = flags & 32;
      f.len = n;
      if (!valid_tx(f))
        return false;
      if (!rtr)
        std::copy_n(payload, n, f.data.begin());
      f.timestamp_us = ts;
      if (clock && clock->has_lock())
        f.host_timestamp_us = clock->device_to_host_us(ts);
    }
  }
  if (pos != b.size())
    return false;
  u = next;
  out = std::move(d);
  return true;
}
} // namespace wispcan
