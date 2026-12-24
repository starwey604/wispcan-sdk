#pragma once
#include "little_endian.h"
#include "wispcan/batch_codec.hpp"
#include "wispcan/native_proto.h"
#include <algorithm>
namespace wispcan::detail {
// The span is borrowed until the sink returns. Validate the entire request
// before the first write so a bad final frame cannot cause a partial send.
template <class Sink>
void visit_tx_batches(std::span<const CanFrame> frames,
                      const SendBatchOptions &opt, size_t limit, Sink &&sink) {
  if (limit < 16 || limit > WISP_BATCH_MAX_BYTES ||
      opt.expect_rx > WISP_BATCH_MAX_FRAMES)
    throw WispError("Invalid batch options");
  auto record_size = [](const CanFrame &f) -> size_t {
    return 8 + (f.rtr ? 0 : ((f.len + 3) & ~3));
  };
  for (auto &f : frames) {
    if (!valid_tx(f) || f.fifo1)
      throw WispError("Invalid TX frame");
    if (8 + record_size(f) > limit)
      throw WispError("Frame exceeds batch limit");
  }
  if (frames.empty())
    return;
  std::array<uint8_t, WISP_BATCH_MAX_BYTES> bytes;
  auto reset = [&] {
    std::fill_n(bytes.begin(), 8, 0);
    bytes[0] = WISP_BATCH_MAGIC_VER;
  };
  reset();
  size_t used = 8;
  for (auto &f : frames) {
    size_t size = record_size(f);
    if (used + size > limit) {
      sink(std::span<const uint8_t>{bytes.data(), used});
      reset();
      used = 8;
    }
    ++bytes[1];
    auto p = bytes.data() + used;
    le::put32(p, f.id | (f.extended ? WISP_ID_IDE : 0) |
                     (f.rtr ? WISP_ID_RTR : 0));
    le::put16(p + 4, f.tx_tag);
    p[6] = f.len;
    p[7] = (f.fd ? WISP_FRM_FDF : 0) | (f.brs ? WISP_FRM_BRS : 0) |
           (f.esi ? WISP_FRM_ESI : 0) | (f.tx_echo ? WISP_FRM_TX_ECHO : 0);
    size_t n = f.rtr ? 0 : f.len;
    std::copy_n(f.data.data(), n, p + 8);
    std::fill(p + 8 + n, p + size, 0);
    used += size;
  }
  bytes[2] = opt.flush_hint ? WISP_BOUT_FLUSH_HINT : 0;
  bytes[3] = opt.expect_rx;
  le::put32(bytes.data() + 4, opt.expect_timeout_us);
  sink(std::span<const uint8_t>{bytes.data(), used});
}
} // namespace wispcan::detail
